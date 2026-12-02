#include "bt360_hid_parse.h"
#include "btstack_hid_parser.h"
#include <string.h>

static int str_contains_ci(const char* haystack, const char* needle) {
    size_t i, j;
    if (!haystack || !needle || !*needle) {
        return 0;
    }
    for (i = 0; haystack[i]; i++) {
        for (j = 0; needle[j]; j++) {
            char a = haystack[i + j];
            char b = needle[j];
            if (!a) return 0;
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

static SHORT u8_to_s16_axis(uint8_t v, BOOL invert) {
    int32_t s = ((int32_t)v - 128) * 256;
    if (invert) s = -s;
    if (s > 32767)  s = 32767;
    if (s < -32768) s = -32768;
    return (SHORT)s;
}

static SHORT u16_to_s16_axis(uint16_t v, BOOL invert) {
    int32_t s = (int32_t)v - 32768;
    if (invert) s = -s;
    if (s > 32767)  s = 32767;
    if (s < -32768) s = -32768;
    return (SHORT)s;
}

static SHORT switch_12bit_to_s16(uint16_t raw, BOOL invert) {
    int32_t s;
    if (raw < 600u)  raw = 600u;
    if (raw > 3500u) raw = 3500u;
    s = ((int32_t)raw - 2048) * 32767 / 1450;
    if (invert) s = -s;
    if (s > 32767)  s = 32767;
    if (s < -32768) s = -32768;
    return (SHORT)s;
}

static WORD hat_0to7_to_dpad(uint8_t hat) {
    switch (hat & 0x0Fu) {
        case 0: return XINPUT_GAMEPAD_DPAD_UP;
        case 1: return (WORD)(XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_RIGHT);
        case 2: return XINPUT_GAMEPAD_DPAD_RIGHT;
        case 3: return (WORD)(XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_RIGHT);
        case 4: return XINPUT_GAMEPAD_DPAD_DOWN;
        case 5: return (WORD)(XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_LEFT);
        case 6: return XINPUT_GAMEPAD_DPAD_LEFT;
        case 7: return (WORD)(XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_LEFT);
        default: return 0;
    }
}

static uint32_t bt_crc32_seed(uint8_t seed, const uint8_t* data, uint16_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    uint16_t i;
    int      b;
    /* Process seed byte (0xA2 for HID Output Report over BT) */
    crc ^= (uint32_t)seed;
    for (b = 0; b < 8; b++) {
        crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
    }
    for (i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (b = 0; b < 8; b++) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

BT360_PAD_TYPE BtHid_DetectPadType(const char* name, uint16_t vid, uint16_t pid, BOOL isBle) {
    if (vid == 0x054Cu) {
        if (pid == 0x0CE6u || pid == 0x0DF2u)                   return BT_PAD_DUALSENSE;
        if (pid == 0x05C4u || pid == 0x09CCu || pid == 0x0BA0u) return BT_PAD_DS4;
        if (pid == 0x0268u)                                     return BT_PAD_DS3;
    }
    if (vid == 0x057Eu) {
        if (pid == 0x0330u) return BT_PAD_WIIU_PRO;
        if (pid == 0x0306u) return BT_PAD_WII_REMOTE;
        if (pid == 0x2009u || pid == 0x2006u || pid == 0x2007u || pid == 0x2069u || pid == 0x206Au) {
            return BT_PAD_SWITCH_PRO;
        }
    }
    if (vid == 0x045Eu) {
        return BT_PAD_XBOX_BLE;
    }

    if (name != NULL) {
        if (str_contains_ci(name, "DualSense"))             return BT_PAD_DUALSENSE;
        if (str_contains_ci(name, "Wireless Controller"))   return BT_PAD_DS4;
        if (str_contains_ci(name, "RVL-CNT-01-UC"))         return BT_PAD_WIIU_PRO;
        if (str_contains_ci(name, "RVL-CNT-01"))            return BT_PAD_WII_REMOTE;
        if (str_contains_ci(name, "Pro Controller"))        return BT_PAD_SWITCH_PRO;
        if (str_contains_ci(name, "PLAYSTATION(R)3"))       return BT_PAD_DS3;
        if (str_contains_ci(name, "Xbox Wireless"))         return BT_PAD_XBOX_BLE;
    }

    (void)isBle;
    return BT_PAD_GENERIC_HID;
}

const char* BtHid_PadTypeName(BT360_PAD_TYPE type) {
    switch (type) {
        case BT_PAD_DS4:         return "DualShock 4";
        case BT_PAD_DUALSENSE:   return "DualSense";
        case BT_PAD_SWITCH_PRO:  return "Switch Pro";
        case BT_PAD_DS3:         return "DualShock 3";
        case BT_PAD_XBOX_BLE:    return "Xbox BT (BLE)";
        case BT_PAD_WII_REMOTE:  return "Wii Remote";
        case BT_PAD_WIIU_PRO:    return "Wii U Pro";
        case BT_PAD_GENERIC_HID: return "Generic HID";
        default:                 return "Unknown";
    }
}

/* --- DualShock 4 (Report 0x11 full 78-byte or Report 0x01 basic 10-byte) --- */
static BOOL parse_ds4(const uint8_t* r, uint16_t len, XINPUT_GAMEPAD* gp, BOOL* guide) {
    const uint8_t* p;
    uint8_t b0, b1, b2;

    if (len >= 12u && r[0] == 0x11u) {
        p = &r[3]; /* 0x11, flags1, flags2, LX, LY, RX, RY, btn0, btn1, btn2, LT, RT */
    } else if (len >= 10u && r[0] == 0x01u) {
        p = &r[1];
    } else {
        return FALSE;
    }

    gp->sThumbLX = u8_to_s16_axis(p[0], FALSE);
    gp->sThumbLY = u8_to_s16_axis(p[1], TRUE);
    gp->sThumbRX = u8_to_s16_axis(p[2], FALSE);
    gp->sThumbRY = u8_to_s16_axis(p[3], TRUE);

    b0 = p[4];
    b1 = p[5];
    b2 = p[6];

    gp->wButtons |= hat_0to7_to_dpad(b0 & 0x0Fu);
    if (b0 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_X; /* Square */
    if (b0 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_A; /* Cross  */
    if (b0 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_B; /* Circle */
    if (b0 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_Y; /* Triangle */

    if (b1 & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
    if (b1 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
    if (b1 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_BACK;  /* Share */
    if (b1 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_START; /* Options */
    if (b1 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
    if (b1 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;

    *guide = ((b2 & 0x01u) != 0) ? TRUE : FALSE;

    gp->bLeftTrigger  = p[7];
    gp->bRightTrigger = p[8];
    if (gp->bLeftTrigger == 0 && (b1 & 0x04u))  gp->bLeftTrigger  = 255u;
    if (gp->bRightTrigger == 0 && (b1 & 0x08u)) gp->bRightTrigger = 255u;
    return TRUE;
}

/* --- DualSense (Report 0x31 full 78-byte after Feature 0x05, or basic Report 0x01) --- */
static BOOL parse_dualsense(const uint8_t* r, uint16_t len, XINPUT_GAMEPAD* gp, BOOL* guide) {
    if (len >= 12u && r[0] == 0x31u) {
        /* 0x31, seq, LX, LY, RX, RY, LT, RT, cnt, btn0, btn1, btn2 */
        uint8_t b0 = r[9];
        uint8_t b1 = r[10];
        uint8_t b2 = r[11];

        gp->sThumbLX      = u8_to_s16_axis(r[2], FALSE);
        gp->sThumbLY      = u8_to_s16_axis(r[3], TRUE);
        gp->sThumbRX      = u8_to_s16_axis(r[4], FALSE);
        gp->sThumbRY      = u8_to_s16_axis(r[5], TRUE);
        gp->bLeftTrigger  = r[6];
        gp->bRightTrigger = r[7];

        gp->wButtons |= hat_0to7_to_dpad(b0 & 0x0Fu);
        if (b0 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_X;
        if (b0 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_A;
        if (b0 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_B;
        if (b0 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_Y;

        if (b1 & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
        if (b1 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
        if (b1 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_BACK;
        if (b1 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_START;
        if (b1 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
        if (b1 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;

        *guide = ((b2 & 0x01u) != 0) ? TRUE : FALSE;
        return TRUE;
    }
    if (len >= 11u && r[0] == 0x01u) {
        /* USB DualSense Input Report 0x01: LX, LY, RX, RY, LT, RT, seq, btn0, btn1, btn2 */
        uint8_t b0 = r[8];
        uint8_t b1 = r[9];
        uint8_t b2 = r[10];

        gp->sThumbLX      = u8_to_s16_axis(r[1], FALSE);
        gp->sThumbLY      = u8_to_s16_axis(r[2], TRUE);
        gp->sThumbRX      = u8_to_s16_axis(r[3], FALSE);
        gp->sThumbRY      = u8_to_s16_axis(r[4], TRUE);
        gp->bLeftTrigger  = r[5];
        gp->bRightTrigger = r[6];

        gp->wButtons |= hat_0to7_to_dpad(b0 & 0x0Fu);
        if (b0 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_X;
        if (b0 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_A;
        if (b0 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_B;
        if (b0 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_Y;

        if (b1 & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
        if (b1 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
        if (b1 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_BACK;
        if (b1 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_START;
        if (b1 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
        if (b1 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;

        *guide = ((b2 & 0x01u) != 0) ? TRUE : FALSE;
        return TRUE;
    }
    return FALSE;
}

/* --- Switch Pro Controller (Report 0x30 full 60Hz after subcmd 0x03 0x30, or 0x3F fallback) --- */
static BOOL parse_switch_pro(const uint8_t* r, uint16_t len, XINPUT_GAMEPAD* gp, BOOL* guide) {
    if (len >= 12u && r[0] == 0x30u) {
        uint8_t br = r[3]; /* Y=01, X=02, B=04, A=08, R=40, ZR=80 */
        uint8_t bm = r[4]; /* -=01, +=02, RS=04, LS=08, Home=10 */
        uint8_t bl = r[5]; /* Down=01, Up=02, Right=04, Left=08, L=40, ZL=80 */
        uint16_t lx = (uint16_t)(r[6] | ((uint16_t)(r[7] & 0x0Fu) << 8));
        uint16_t ly = (uint16_t)((r[7] >> 4) | ((uint16_t)r[8] << 4));
        uint16_t rx = (uint16_t)(r[9] | ((uint16_t)(r[10] & 0x0Fu) << 8));
        uint16_t ry = (uint16_t)((r[10] >> 4) | ((uint16_t)r[11] << 4));

        /* Positional Xbox layout (bottom=A, right=B, left=X, top=Y) */
        if (br & 0x04u) gp->wButtons |= XINPUT_GAMEPAD_A; /* Switch B */
        if (br & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_B; /* Switch A */
        if (br & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_X; /* Switch Y */
        if (br & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_Y; /* Switch X */
        if (br & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
        if (br & 0x80u) gp->bRightTrigger = 255u;

        if (bm & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_BACK;
        if (bm & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_START;
        if (bm & 0x04u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;
        if (bm & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
        *guide = ((bm & 0x10u) != 0) ? TRUE : FALSE;

        if (bl & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;
        if (bl & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_UP;
        if (bl & 0x04u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_RIGHT;
        if (bl & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_LEFT;
        if (bl & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
        if (bl & 0x80u) gp->bLeftTrigger = 255u;

        gp->sThumbLX = switch_12bit_to_s16(lx, FALSE);
        gp->sThumbLY = switch_12bit_to_s16(ly, FALSE); /* Switch Y+ is already up */
        gp->sThumbRX = switch_12bit_to_s16(rx, FALSE);
        gp->sThumbRY = switch_12bit_to_s16(ry, FALSE);
        return TRUE;
    }
    return FALSE;
}

/* --- DualShock 3 (49-byte Report 0x01) --- */
static BOOL parse_ds3(const uint8_t* r, uint16_t len, XINPUT_GAMEPAD* gp, BOOL* guide) {
    uint8_t b0, b1, b2;
    if (len < 20u || r[0] != 0x01u) {
        return FALSE;
    }
    b0 = r[2];
    b1 = r[3];
    b2 = r[4];

    if (b0 & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_BACK;
    if (b0 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
    if (b0 & 0x04u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;
    if (b0 & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_START;
    if (b0 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_UP;
    if (b0 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_RIGHT;
    if (b0 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;
    if (b0 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_LEFT;

    if (b1 & 0x04u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
    if (b1 & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
    if (b1 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_Y;
    if (b1 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_B;
    if (b1 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_A;
    if (b1 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_X;

    *guide = ((b2 & 0x01u) != 0) ? TRUE : FALSE;

    gp->sThumbLX      = u8_to_s16_axis(r[6], FALSE);
    gp->sThumbLY      = u8_to_s16_axis(r[7], TRUE);
    gp->sThumbRX      = u8_to_s16_axis(r[8], FALSE);
    gp->sThumbRY      = u8_to_s16_axis(r[9], TRUE);
    gp->bLeftTrigger  = r[18];
    gp->bRightTrigger = r[19];
    if (gp->bLeftTrigger == 0 && (b1 & 0x01u))  gp->bLeftTrigger  = 255u;
    if (gp->bRightTrigger == 0 && (b1 & 0x02u)) gp->bRightTrigger = 255u;
    return TRUE;
}

/* --- Xbox One S / Series X|S over BLE HOGP (Input Report 0x01, 15 or 16 bytes) --- */
static BOOL parse_xbox_ble(const uint8_t* r, uint16_t len, XINPUT_GAMEPAD* gp, BOOL* guide) {
    const uint8_t* p = r;
    uint16_t lx, ly, rx, ry, lt, rt;
    uint8_t  hat, b0, b1;

    /* HIDS Host may deliver report with or without leading 0x01 report ID */
    if (len >= 16u && r[0] == 0x01u && len != 16u) {
        p   = &r[1];
        len = (uint16_t)(len - 1u);
    }
    if (len < 15u) {
        return FALSE;
    }

    lx = (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
    ly = (uint16_t)((uint16_t)p[2] | ((uint16_t)p[3] << 8));
    rx = (uint16_t)((uint16_t)p[4] | ((uint16_t)p[5] << 8));
    ry = (uint16_t)((uint16_t)p[6] | ((uint16_t)p[7] << 8));
    lt = (uint16_t)((uint16_t)p[8] | ((uint16_t)(p[9] & 0x03u) << 8));
    rt = (uint16_t)((uint16_t)p[10] | ((uint16_t)(p[11] & 0x03u) << 8));

    gp->sThumbLX      = u16_to_s16_axis(lx, FALSE);
    gp->sThumbLY      = u16_to_s16_axis(ly, TRUE);
    gp->sThumbRX      = u16_to_s16_axis(rx, FALSE);
    gp->sThumbRY      = u16_to_s16_axis(ry, TRUE);
    gp->bLeftTrigger  = (BYTE)(lt >> 2);
    gp->bRightTrigger = (BYTE)(rt >> 2);

    hat = p[12];
    if (hat >= 1u && hat <= 8u) {
        gp->wButtons |= hat_0to7_to_dpad((uint8_t)(hat - 1u));
    }

    b0 = p[13];
    b1 = p[14];
    if (b0 & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_A;
    if (b0 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_B;
    if (b0 & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_X;
    if (b0 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_Y;
    if (b0 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
    if (b0 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;

    if (b1 & 0x04u) gp->wButtons |= XINPUT_GAMEPAD_BACK;
    if (b1 & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_START;
    *guide = ((b1 & 0x10u) != 0) ? TRUE : FALSE;
    if (b1 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
    if (b1 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;
    return TRUE;
}

/* --- Fallback parser when SDP returned no HID descriptor (e.g. Android/ShanWan/iPega Report 0x07, 11 bytes) --- */
static BOOL parse_android_no_desc(const uint8_t* r, uint16_t len, XINPUT_GAMEPAD* gp, BOOL* guide) {
    if (len >= 10u && r[0] == 0x07u) {
        /* Standard Android HID Gamepad Report 0x07 (11 bytes):
         * [0]=0x07, [1]=LX, [2]=LY, [3]=RX, [4]=RY, [5]=Hat(0..7), [6]=Btn0, [7]=Btn1, [8]=LT, [9]=RT, [10]=Home */
        uint8_t hat = r[5] & 0x0Fu;
        uint8_t b0  = r[6];
        uint8_t b1  = r[7];

        gp->sThumbLX = u8_to_s16_axis(r[1], FALSE);
        gp->sThumbLY = u8_to_s16_axis(r[2], TRUE);
        gp->sThumbRX = u8_to_s16_axis(r[3], FALSE);
        gp->sThumbRY = u8_to_s16_axis(r[4], TRUE);

        gp->wButtons |= hat_0to7_to_dpad(hat);
        if (b0 & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_A;
        if (b0 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_B;
        if (b0 & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_X;
        if (b0 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_Y;
        if (b0 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
        if (b0 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;

        if (b1 & 0x04u) gp->wButtons |= XINPUT_GAMEPAD_BACK;
        if (b1 & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_START;
        /* Note: On Ipega (e.g. PG-9068) Report 0x07, do NOT map b1&0x10 to Guide (some pads use it as L1/extra);
         * real Home/Guide arrives in r[10] bit 0 (Consumer AC Home). */
        if (b1 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
        if (b1 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;

        gp->bLeftTrigger  = r[8];
        gp->bRightTrigger = r[9];
        if (gp->bLeftTrigger == 0 && (b1 & 0x01u))  gp->bLeftTrigger  = 255u;
        if (gp->bRightTrigger == 0 && (b1 & 0x02u)) gp->bRightTrigger = 255u;
        if (len >= 11u && (r[10] & 0x01u)) {
            *guide = TRUE;
        }
        return TRUE;
    }
    if (len >= 8u) {
        /* Generic 8-byte HID gamepad fallback (LX, LY, RX, RY, Hat+Btn, Btn1, Btn2) */
        const uint8_t* p = (r[0] <= 0x0Fu && len >= 9u) ? &r[1] : r;
        gp->sThumbLX = u8_to_s16_axis(p[0], FALSE);
        gp->sThumbLY = u8_to_s16_axis(p[1], TRUE);
        gp->sThumbRX = u8_to_s16_axis(p[2], FALSE);
        gp->sThumbRY = u8_to_s16_axis(p[3], TRUE);
        gp->wButtons |= hat_0to7_to_dpad(p[4] & 0x0Fu);
        if (p[4] & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_X;
        if (p[4] & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_A;
        if (p[4] & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_B;
        if (p[4] & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_Y;
        if (p[5] & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
        if (p[5] & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
        if (p[5] & 0x04u) gp->bLeftTrigger  = 255u;
        if (p[5] & 0x08u) gp->bRightTrigger = 255u;
        if (p[5] & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_BACK;
        if (p[5] & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_START;
        if (p[5] & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
        if (p[5] & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;
        return TRUE;
    }
    return FALSE;
}

/* --- Generic HID Parser using BTstack's btstack_hid_parser (8BitDo D-Input / generic BT) --- */
static BOOL parse_generic_hid(const uint8_t* r, uint16_t len, const uint8_t* desc, uint16_t descLen, XINPUT_GAMEPAD* gp, BOOL* guide) {
    btstack_hid_parser_t parser;
    uint16_t usagePage, usage;
    int32_t  value;
    BOOL     parsedAny = FALSE;

    int      maxFields = 128;
    BOOL     hasZ  = FALSE;
    BOOL     hasRz = FALSE;
    int32_t  zVal  = 0;

    if (desc == NULL || descLen < 4u || (desc[0] != 0x05u && desc[0] != 0x06u)) {
        return parse_android_no_desc(r, len, gp, guide);
    }
    while (descLen > 0u && desc[descLen - 1u] == 0x00u) {
        descLen--;
    }
    if (descLen < 4u) {
        return parse_android_no_desc(r, len, gp, guide);
    }

    btstack_hid_parser_init(&parser, desc, descLen, HID_REPORT_TYPE_INPUT, r, len);
    while (maxFields-- > 0 && btstack_hid_parser_has_more(&parser)) {
        btstack_hid_parser_get_field(&parser, &usagePage, &usage, &value);
        parsedAny = TRUE;

        if (usagePage == 0x01u) { /* Generic Desktop */
            int32_t logMin = parser.usage_iterator.global_logical_minimum;
            int32_t logMax = parser.usage_iterator.global_logical_maximum;
            int32_t scaled = 0;

            if (logMax > logMin) {
                if (value < logMin) value = logMin;
                if (value > logMax) value = logMax;
                scaled = (int32_t)(((int64_t)(value - logMin) * 65535LL) / (int64_t)(logMax - logMin)) - 32768;
            }
            if (scaled > 32767)  scaled = 32767;
            if (scaled < -32767) scaled = -32767; /* Prevent -(-32768) 16-bit overflow on inverted Y axes */

            switch (usage) {
                case 0x30u: gp->sThumbLX = (SHORT)scaled; break;
                case 0x31u: gp->sThumbLY = (SHORT)(-scaled); break;
                case 0x32u: hasZ = TRUE; zVal = scaled; gp->sThumbRX = (SHORT)scaled; break;
                case 0x35u: hasRz = TRUE; gp->sThumbRY = (SHORT)(-scaled); break;
                case 0x33u: gp->bLeftTrigger  = (BYTE)((scaled + 32768) >> 8); break;
                case 0x34u: gp->bRightTrigger = (BYTE)((scaled + 32768) >> 8); break;
                case 0x39u: /* Hat Switch */
                    if (value >= logMin && value <= logMin + 7) {
                        gp->wButtons |= hat_0to7_to_dpad((uint8_t)(value - logMin));
                    }
                    break;
                default: break;
            }
        } else if (usagePage == 0x02u) { /* Simulation Controls (8BitDo / modern D-Input triggers) */
            int32_t logMin = parser.usage_iterator.global_logical_minimum;
            int32_t logMax = parser.usage_iterator.global_logical_maximum;
            int32_t trig   = 0;
            if (logMax > logMin) {
                if (value < logMin) value = logMin;
                if (value > logMax) value = logMax;
                trig = (int32_t)(((int64_t)(value - logMin) * 255LL) / (int64_t)(logMax - logMin));
            }
            if (trig < 0) trig = 0;
            if (trig > 255) trig = 255;
            if (usage == 0xC5u) gp->bLeftTrigger  = (BYTE)trig; /* Brake -> LT */
            if (usage == 0xC4u) gp->bRightTrigger = (BYTE)trig; /* Accelerator -> RT */
        } else if (usagePage == 0x09u && value != 0) { /* Buttons (standard Android/8BitDo/Ipega D-Input order) */
            switch (usage) {
                case 1u:  gp->wButtons |= XINPUT_GAMEPAD_A; break;
                case 2u:  gp->wButtons |= XINPUT_GAMEPAD_B; break;
                case 4u:  gp->wButtons |= XINPUT_GAMEPAD_X; break;
                case 5u:  gp->wButtons |= XINPUT_GAMEPAD_Y; break;
                case 7u:  gp->wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER; break;
                case 8u:  gp->wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER; break;
                case 9u:  gp->bLeftTrigger  = 255u; break;
                case 10u: gp->bRightTrigger = 255u; break;
                case 11u: gp->wButtons |= XINPUT_GAMEPAD_BACK; break;
                case 12u: gp->wButtons |= XINPUT_GAMEPAD_START; break;
                /* Button 13 intentionally NOT bound to Guide on generic HID (prevents Ipega L1/extra firing Guide;
                 * real Home/Guide on generic HID uses Consumer Page 0x0C AC Home 0x0223 below). */
                case 14u: gp->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB; break;
                case 15u: gp->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB; break;
                default:  break;
            }
        } else if (usagePage == 0x0Cu && value != 0) { /* Consumer Control Page */
            if (usage == 0x0223u) { /* AC Home -> Xbox Guide */
                *guide = TRUE;
            }
        }
    }
    /* Combined Z-axis trigger support (some generic/iPega modes map LT>center & RT<center on Z when no Rz exists) */
    if (hasZ && !hasRz && gp->bLeftTrigger == 0u && gp->bRightTrigger == 0u) {
        gp->sThumbRX = 0;
        if (zVal > 1024) {
            gp->bLeftTrigger = (BYTE)((zVal * 255) / 32767);
        } else if (zVal < -1024) {
            gp->bRightTrigger = (BYTE)(((-zVal) * 255) / 32767);
        }
    }
    return parsedAny;
}

/* --- Nintendo Wii Remote (Reports 0x30..0x35 core buttons, sideways NES/emulator layout) --- */
static BOOL parse_wii_remote(const uint8_t* r, uint16_t len, XINPUT_GAMEPAD* gp, BOOL* guide) {
    uint8_t b0, b1;
    if (len < 3u || r[0] < 0x30u || r[0] > 0x3Fu) return FALSE;
    b0 = r[1];
    b1 = r[2];
    /* Sideways Wii Remote layout (ideal for emulators & 2D games): D-Pad rotated 90 deg CCW */
    if (b0 & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;
    if (b0 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_UP;
    if (b0 & 0x04u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_RIGHT;
    if (b0 & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_LEFT;
    if (b0 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_START; /* + */
    if (b1 & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_A;     /* 2 */
    if (b1 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_B;     /* 1 */
    if (b1 & 0x04u) gp->wButtons |= XINPUT_GAMEPAD_X;     /* B */
    if (b1 & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_Y;     /* A */
    if (b1 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_BACK;  /* - */
    *guide = ((b1 & 0x80u) != 0u) ? TRUE : FALSE;         /* Home */
    return TRUE;
}

/* --- Nintendo Wii U Pro Controller (Report 0x32 / 0x35 extension bytes) --- */
static BOOL parse_wiiu_pro(const uint8_t* r, uint16_t len, XINPUT_GAMEPAD* gp, BOOL* guide) {
    const uint8_t* ext;
    uint16_t lx, rx, ly, ry;
    uint8_t  b0, b1, b2;
    if (r[0] == 0x32u && len >= 14u) {
        ext = &r[3];
    } else if (r[0] == 0x35u && len >= 17u) {
        ext = &r[6];
    } else {
        return parse_wii_remote(r, len, gp, guide);
    }
    lx = (uint16_t)((uint16_t)ext[0] | ((uint16_t)(ext[1] & 0x0Fu) << 8));
    rx = (uint16_t)((uint16_t)ext[2] | ((uint16_t)(ext[3] & 0x0Fu) << 8));
    ly = (uint16_t)((uint16_t)ext[4] | ((uint16_t)(ext[5] & 0x0Fu) << 8));
    ry = (uint16_t)((uint16_t)ext[6] | ((uint16_t)(ext[7] & 0x0Fu) << 8));
    gp->sThumbLX = switch_12bit_to_s16(lx, FALSE);
    gp->sThumbLY = switch_12bit_to_s16(ly, FALSE);
    gp->sThumbRX = switch_12bit_to_s16(rx, FALSE);
    gp->sThumbRY = switch_12bit_to_s16(ry, FALSE);

    /* Wii U Pro buttons are active-LOW */
    b0 = (uint8_t)(~ext[8]);
    b1 = (uint8_t)(~ext[9]);
    b2 = (uint8_t)(~ext[10]);

    if (b0 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER; /* R */
    if (b0 & 0x04u) gp->wButtons |= XINPUT_GAMEPAD_START;          /* + */
    if (b0 & 0x08u) *guide = TRUE;                                 /* Home */
    if (b0 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_BACK;           /* - */
    if (b0 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;  /* L */
    if (b0 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;
    if (b0 & 0x80u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_RIGHT;

    if (b1 & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_UP;
    if (b1 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_DPAD_LEFT;
    if (b1 & 0x04u) gp->bRightTrigger = 255u;                      /* ZR */
    if (b1 & 0x08u) gp->wButtons |= XINPUT_GAMEPAD_Y;              /* X (top) */
    if (b1 & 0x10u) gp->wButtons |= XINPUT_GAMEPAD_B;              /* A (right) */
    if (b1 & 0x20u) gp->wButtons |= XINPUT_GAMEPAD_X;              /* Y (left) */
    if (b1 & 0x40u) gp->wButtons |= XINPUT_GAMEPAD_A;              /* B (bottom) */
    if (b1 & 0x80u) gp->bLeftTrigger = 255u;                       /* ZL */

    if (b2 & 0x02u) gp->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
    if (b2 & 0x01u) gp->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;
    return TRUE;
}

BOOL BtHid_ParseReport(
    BT360_PAD_TYPE  padType,
    const uint8_t*  report,
    uint16_t        reportLen,
    const uint8_t*  hidDescriptor,
    uint16_t        hidDescriptorLen,
    XINPUT_GAMEPAD* outGamepad,
    BOOL*           outGuide
) {
    if (report == NULL || reportLen == 0 || outGamepad == NULL || outGuide == NULL) {
        return FALSE;
    }

    memset(outGamepad, 0, sizeof(*outGamepad));
    *outGuide = FALSE;

    switch (padType) {
        case BT_PAD_DS4:         return parse_ds4(report, reportLen, outGamepad, outGuide);
        case BT_PAD_DUALSENSE:   return parse_dualsense(report, reportLen, outGamepad, outGuide);
        case BT_PAD_SWITCH_PRO:  return parse_switch_pro(report, reportLen, outGamepad, outGuide);
        case BT_PAD_DS3:         return parse_ds3(report, reportLen, outGamepad, outGuide);
        case BT_PAD_XBOX_BLE:    return parse_xbox_ble(report, reportLen, outGamepad, outGuide);
        case BT_PAD_WII_REMOTE:  return parse_wii_remote(report, reportLen, outGamepad, outGuide);
        case BT_PAD_WIIU_PRO:    return parse_wiiu_pro(report, reportLen, outGamepad, outGuide);
        case BT_PAD_GENERIC_HID:
        default:                 return parse_generic_hid(report, reportLen, hidDescriptor, hidDescriptorLen, outGamepad, outGuide);
    }
}

uint16_t BtHid_BuildDs4Rumble(uint8_t* outBuf, uint16_t cap, uint8_t left, uint8_t right) {
    uint32_t crc;
    if (outBuf == NULL || cap < 78u) {
        return 0;
    }
    memset(outBuf, 0, 78u);
    outBuf[0] = 0x11u; /* BT Report ID */
    outBuf[1] = 0xC0u; /* Poll rate + HID */
    outBuf[3] = 0x03u; /* Enable rumble + lightbar */
    outBuf[6] = right; /* Weak/right motor */
    outBuf[7] = left;  /* Strong/left motor */
    outBuf[8] = 0x00u; /* Lightbar R */
    outBuf[9] = 0x30u; /* Lightbar G (Xbox green!) */
    outBuf[10]= 0x08u; /* Lightbar B */
    crc = bt_crc32_seed(0xA2u, outBuf, 74u);
    outBuf[74] = (uint8_t)(crc & 0xFFu);
    outBuf[75] = (uint8_t)((crc >> 8) & 0xFFu);
    outBuf[76] = (uint8_t)((crc >> 16) & 0xFFu);
    outBuf[77] = (uint8_t)((crc >> 24) & 0xFFu);
    return 78u;
}

uint16_t BtHid_BuildDs4UsbRumble(uint8_t* outBuf, uint16_t cap, uint8_t left, uint8_t right) {
    if (outBuf == NULL || cap < 32u) {
        return 0;
    }
    memset(outBuf, 0, 32u);
    outBuf[0]  = 0x05u; /* USB Output Report ID 0x05 */
    outBuf[1]  = 0xF7u; /* Enable rumble + lightbar + 3.5mm headphone jack volume */
    outBuf[4]  = right; /* Weak/right motor */
    outBuf[5]  = left;  /* Strong/left motor */
    outBuf[6]  = 0x00u; /* Lightbar R */
    outBuf[7]  = 0x30u; /* Lightbar G (Xbox green) */
    outBuf[8]  = 0x08u; /* Lightbar B */
    outBuf[19] = 0x50u; /* 3.5mm Headphone Left Volume */
    outBuf[20] = 0x50u; /* 3.5mm Headphone Right Volume */
    return 32u;
}

uint16_t BtHid_BuildDualSenseRumble(uint8_t* outBuf, uint16_t cap, uint8_t left, uint8_t right) {
    uint32_t crc;
    if (outBuf == NULL || cap < 78u) {
        return 0;
    }
    memset(outBuf, 0, 78u);
    outBuf[0] = 0x31u; /* DualSense BT Output Report */
    outBuf[1] = 0x02u; /* BT tag */
    outBuf[2] = 0x03u; /* Valid flag 0: rumble emulation */
    outBuf[3] = 0x04u; /* Valid flag 1: lightbar */
    outBuf[4] = right; /* Right motor */
    outBuf[5] = left;  /* Left motor */
    outBuf[46]= 0x00u; /* Lightbar R */
    outBuf[47]= 0x40u; /* Lightbar G */
    outBuf[48]= 0x10u; /* Lightbar B */
    crc = bt_crc32_seed(0xA2u, outBuf, 74u);
    outBuf[74] = (uint8_t)(crc & 0xFFu);
    outBuf[75] = (uint8_t)((crc >> 8) & 0xFFu);
    outBuf[76] = (uint8_t)((crc >> 16) & 0xFFu);
    outBuf[77] = (uint8_t)((crc >> 24) & 0xFFu);
    return 78u;
}

uint16_t BtHid_BuildDualSenseUsbRumble(uint8_t* outBuf, uint16_t cap, uint8_t left, uint8_t right) {
    if (outBuf == NULL || cap < 48u) {
        return 0;
    }
    memset(outBuf, 0, 48u);
    outBuf[0]  = 0x02u; /* USB Output Report ID 0x02 */
    outBuf[1]  = 0x03u; /* Valid flag 0: rumble emulation */
    outBuf[2]  = 0x04u; /* Valid flag 1: lightbar */
    outBuf[3]  = right; /* Right motor */
    outBuf[4]  = left;  /* Left motor */
    outBuf[45] = 0x00u; /* Lightbar R */
    outBuf[46] = 0x40u; /* Lightbar G */
    outBuf[47] = 0x10u; /* Lightbar B */
    return 48u;
}

uint16_t BtHid_BuildDs3LedRumble(uint8_t* outBuf, uint16_t cap, uint8_t playerIndex, uint8_t left, uint8_t right) {
    static const uint8_t ledBit[4] = { 0x02u, 0x04u, 0x08u, 0x10u };
    if (outBuf == NULL || cap < 49u) {
        return 0;
    }
    memset(outBuf, 0, 49u);
    outBuf[0]  = 0x01u; /* Output Report ID 0x01 */
    outBuf[1]  = 0x00u;
    outBuf[2]  = (right > 0) ? 0xFEu : 0x00u; /* Right motor duration */
    outBuf[3]  = (right > 0) ? 0x01u : 0x00u; /* Right motor on/off */
    outBuf[4]  = (left  > 0) ? 0xFEu : 0x00u; /* Left motor duration */
    outBuf[5]  = left;                         /* Left motor strength */
    outBuf[10] = ledBit[playerIndex & 3u];     /* Player 1..4 LED */
    /* LED 4..1 blink config: solid on */
    outBuf[11] = 0xFFu; outBuf[12] = 0x27u; outBuf[13] = 0x10u; outBuf[14] = 0x00u; outBuf[15] = 0x32u;
    outBuf[16] = 0xFFu; outBuf[17] = 0x27u; outBuf[18] = 0x10u; outBuf[19] = 0x00u; outBuf[20] = 0x32u;
    outBuf[21] = 0xFFu; outBuf[22] = 0x27u; outBuf[23] = 0x10u; outBuf[24] = 0x00u; outBuf[25] = 0x32u;
    outBuf[26] = 0xFFu; outBuf[27] = 0x27u; outBuf[28] = 0x10u; outBuf[29] = 0x00u; outBuf[30] = 0x32u;
    return 49u;
}

uint16_t BtHid_BuildXboxBleRumble(uint8_t* outBuf, uint16_t cap, uint8_t left, uint8_t right) {
    if (outBuf == NULL || cap < 8u) {
        return 0;
    }
    outBuf[0] = 0x03u; /* Enable main left + right motors */
    outBuf[1] = 0x00u; /* Left trigger motor */
    outBuf[2] = 0x00u; /* Right trigger motor */
    outBuf[3] = (uint8_t)((uint16_t)left * 100u / 255u);
    outBuf[4] = (uint8_t)((uint16_t)right * 100u / 255u);
    outBuf[5] = 0xFFu; /* Duration */
    outBuf[6] = 0x00u; /* Delay */
    outBuf[7] = 0x00u; /* Loop count */
    return 8u;
}

uint16_t BtHid_BuildSwitchProSubcmd(uint8_t* outBuf, uint16_t cap, uint8_t packetCounter,
                                    uint8_t subcmd, const uint8_t* arg, uint8_t argLen) {
    if (outBuf == NULL || cap < (uint16_t)(11u + argLen)) {
        return 0;
    }
    memset(outBuf, 0, (size_t)(11u + argLen));
    outBuf[0]  = 0x01u; /* Output report 0x01: rumble + subcommand */
    outBuf[1]  = (uint8_t)(packetCounter & 0x0Fu);
    /* Neutral rumble data */
    outBuf[2]  = 0x00u; outBuf[3] = 0x01u; outBuf[4] = 0x40u; outBuf[5] = 0x40u;
    outBuf[6]  = 0x00u; outBuf[7] = 0x01u; outBuf[8] = 0x40u; outBuf[9] = 0x40u;
    outBuf[10] = subcmd;
    if (argLen > 0 && arg != NULL) {
        memcpy(&outBuf[11], arg, argLen);
    }
    return (uint16_t)(11u + argLen);
}

static void encode_switch_hd_rumble(uint8_t dst[4], uint8_t strength, BOOL isLowFreq) {
    if (strength < 8u) {
        /* Neutral / stop */
        dst[0] = 0x00u; dst[1] = 0x01u; dst[2] = 0x40u; dst[3] = 0x40u;
        return;
    }
    /* Map 8..255 to Switch HD Rumble encoded amplitude (0x04..0x64) */
    {
        uint8_t amp = (uint8_t)(4u + ((uint32_t)strength * 96u) / 255u);
        uint16_t hf = isLowFreq ? 0x0000u : 0x0180u; /* ~320 Hz high band */
        uint8_t  hfAmp = isLowFreq ? 0x00u : (uint8_t)((amp & 0x7Fu) << 1);
        uint8_t  lf = isLowFreq ? 0x3Eu : 0x40u;     /* ~160 Hz low band */
        uint8_t  lfAmp = isLowFreq ? (uint8_t)(0x40u + (amp >> 1)) : 0x40u;

        dst[0] = (uint8_t)(hf & 0xFFu);
        dst[1] = (uint8_t)(hfAmp + ((hf >> 8) & 0x01u));
        dst[2] = (uint8_t)(lf + ((lfAmp >> 7) & 0x01u));
        dst[3] = (uint8_t)(lfAmp & 0x7Fu);
    }
}

uint16_t BtHid_BuildSwitchProRumble(uint8_t* outBuf, uint16_t cap, uint8_t packetCounter,
                                    uint8_t left, uint8_t right) {
    if (outBuf == NULL || cap < 10u) {
        return 0;
    }
    outBuf[0] = 0x10u; /* Output report 0x10: rumble only */
    outBuf[1] = (uint8_t)(packetCounter & 0x0Fu);
    encode_switch_hd_rumble(&outBuf[2], left,  TRUE);
    encode_switch_hd_rumble(&outBuf[6], right, FALSE);
    return 10u;
}
