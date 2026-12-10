#include "usb_filter.h"
#include "hid_parse.h"

bool UsbFilter_IsKnownGamepadVid(u16 vid) {
    switch (vid) {
        case 0x054Cu: // Sony (PS3/PS4/DualSense y adaptadores PS1/PS2)
        case 0x045Eu: // Microsoft: adaptadores HID (Xbox Classic -> USB)
        case 0x057Eu: // Nintendo
        case 0x0925u: // Lakeview/WiseGroup PS1/PS2
        case 0x0E8Fu: // GreenAsia (adaptadores PS1/PS2)
        case 0x2DC8u: // 8BitDo
        case 0x3537u: // GameSir
        case 0x1949u: // IPEGA
        case 0x0F0Du: // Hori
        case 0x20D6u: // PowerA
        case 0x24C6u: // PowerA (alt)
        case 0x0E6Fu: // PDP
        case 0x0738u: // Mad Catz
        case 0x1BADu: // Mandos Xbox de terceros
        case 0x2563u: // Brook / ShanWan
        case 0x0079u: // DragonRise / Generico USB
        case 0x0810u: // Twin USB / Personal Communication
        case 0x1532u: // Razer
        case 0x2F24u: // Flydigi / terceros
        case 0x044Fu: // Thrustmaster
        case 0x046Du: // Logitech
        case 0x11C0u: // Betop / generico
        case 0x12BDu: // Gembird / generico
            return true;
        default:
            return false;
    }
}

bool UsbFilter_ShouldClaim(
    u16 vid, u16 pid,
    u8 devClass,
    u8 ifClass, u8 ifSubClass, u8 ifProtocol, u8 ifNumber,
    bool genericMode,
    bool keyboardMouse,
    bool isNotedAudio,
    bool usbdSecPatchActive) {
    const bool isXinput = (ifClass == 0xFFu && ifSubClass == 0x5Du && ifProtocol == 0x01u);
    const bool isGip = (ifClass == 0xFFu && ifSubClass == 0x47u && ifProtocol == 0xD0u &&
                        ifNumber == 0u &&
                        (vid != 0x045Eu || Hid_IsKnownGipController(vid, pid)));
    const bool isXid = (ifClass == 0x58u && ifSubClass == 0x42u);

    if (vid == 0x045Eu && !isGip && !isXid && ifClass != 0x03u) {
        return false; // Xbox 360/Kinect/Wi-Fi/XID no reconocido; HID y XID si pasan
    }
    if (vid == 0x057Eu && pid == 0x2009u && ifNumber != 0u) return false; // Switch Pro fantasma

    if (devClass == 0x08u || ifClass == 0x08u) return false; // almacenamiento
    if (devClass == 0x09u || ifClass == 0x09u) return false; // hub
    if (devClass == 0xEFu && !isXinput && !isGip) return false; // composite IAD
    if (devClass == 0x01u || ifClass == 0x01u) return false; // audio USB
    if (ifClass == 0xE0u) return false; // Bluetooth HCI
    if (isNotedAudio) return false;

    if (isXinput) {
        if (usbdSecPatchActive) return false;
    } else if (!isGip && !isXid) {
        if (ifClass != 0x03u) return false; // solo HID
    }

    if (!isXinput && !isGip && !isXid) {
        const bool known = UsbFilter_IsKnownGamepadVid(vid);
        if (!known && !genericMode) return false;

        if (ifSubClass == 0x01u && (ifProtocol == 0x01u || ifProtocol == 0x02u)) {
            // Teclado/raton boot: solo opt-in explicito.
            if (!keyboardMouse) return false;
        } else if (ifSubClass != 0x00u && ifSubClass != 0x01u) {
            if (!genericMode) return false;
        }
    }

    return true;
}
