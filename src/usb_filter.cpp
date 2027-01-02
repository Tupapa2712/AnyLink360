// SPDX-License-Identifier: GPL-3.0-or-later
#include "usb_filter.h"
#include "hid_parse.h"

// Dongles 2.4GHz y mandos que presentan XInput (FF/5D/01) pero que el sistema
// nativo NO maneja: hay que reclamarlos para capturar su entrada. NO se incluye
// aqui la lista general de marcas (GameSir por cable, Logitech, etc.) porque
// esos mandos XInput SI los maneja el sistema nativo y reclamarlos los rompe.
static bool UsbFilter_Is24GHzDongle(u16 vid, u16 pid, u8 devClass) {
    if (vid == 0x045Eu) return false; // nunca interceptar mandos Microsoft XInput oficiales
    if (vid == 0x2563u && pid == 0x0404u) return true; // shanwan iPega PG-9218 (issue #24)
    if (vid == 0x3537u &&
        (pid == 0x100Au || pid == 0x100Bu || pid == 0x100Cu ||
         pid == 0x1034u || pid == 0x1035u || pid == 0x103Eu || pid == 0x10B8u)) {
        return true; // GameSir Cyclone 2 (issue #25/#29), Super Nova y G7 Pro 2.4 GHz
    }
    if (vid == 0x04B4u && pid == 0x2412u) return true; // Flydigi Vader / Apex / Direwolf 2.4 GHz
    if (vid == 0x37D7u &&
        (pid == 0x2401u || pid == 0x2501u || pid == 0x2502u)) {
        return true; // Flydigi V2 (Vader 5 / Apex 5 / Apex 6 / Direwolf 4 V2)
    }
    if (vid == 0x20BCu &&
        (pid == 0x5134u || pid == 0x514Au || pid == 0x5500u || pid == 0x9100u)) {
        return true; // EasySMX / BETOP 2.4 GHz XInput receivers
    }
    if (vid == 0x2F24u) return true;                    // Flydigi / EasySMX 2.4 GHz / receptores
    if (vid == 0x2DC8u &&
        (pid == 0x3106u || pid == 0x3107u || pid == 0x3109u || pid == 0x310Au)) {
        return true; // 8BitDo 2.4 GHz receivers
    }
    if (devClass == 0xEFu) return true; // dongles 2.4GHz XInput compuestos IAD (Super Nova / Vader 4 Pro)
    return false;
}

bool UsbFilter_IsColdBoot24GHzAllowlisted(u16 vid, u16 pid) {
    if (vid == 0x045Eu) return false; // nunca tocar Microsoft
    if (vid == 0x2563u && pid == 0x0404u) return true; // iPega PG-9218 (#24)
    if (vid == 0x3537u &&
        (pid == 0x100Au || pid == 0x100Bu || pid == 0x100Cu ||
         pid == 0x1034u || pid == 0x1035u || pid == 0x103Eu || pid == 0x10B8u)) {
        return true; // GameSir 2.4 GHz (#25/#29)
    }
    if (vid == 0x04B4u && pid == 0x2412u) return true; // Flydigi 2.4 GHz (#38/#40)
    if (vid == 0x37D7u &&
        (pid == 0x2401u || pid == 0x2501u || pid == 0x2502u)) {
        return true; // Flydigi V2 2.4 GHz
    }
    if (vid == 0x20BCu &&
        (pid == 0x5134u || pid == 0x514Au || pid == 0x5500u || pid == 0x9100u)) {
        return true; // EasySMX / BETOP 2.4 GHz
    }
    if (vid == 0x2DC8u &&
        (pid == 0x3106u || pid == 0x3107u || pid == 0x3109u || pid == 0x310Au)) {
        return true; // 8BitDo 2.4 GHz
    }
    return false;
}

// Adaptadores raphnet para mandos de Wii (Classic, guitarras). PIDs de usb.ids y de
// SDL_GameControllerDB. No entra el fabricante entero: con el mismo VID hay adaptadores
// de N64 y GameCube, ratones, teclados, reles y sensores, que siguen como estaban.
bool UsbFilter_IsRaphnetWii(u16 vid, u16 pid) {
    if (vid != 0x289Bu) return false;
    switch (pid) {
        case 0x0010u: case 0x0012u: case 0x0014u:   // WUSBMote 1.2, 1.2.1 y 1.3, modo joystick
        case 0x002Bu: case 0x002Cu: case 0x0080u:   // Wii Classic Adapter y V3
            return true;
        default:
            return false;
    }
}

bool UsbFilter_IsColdBootHidControllerAllowlisted(u16 vid, u16 pid) {
    if (vid == 0x045Eu) return false; // Microsoft: nativo XInput/GIP, nunca resetear
    if (vid == 0x2357u) return false; // dongle Bluetooth
    switch (vid) {
        case 0x054Cu: // Sony PS3/DS4/DualSense por cable
            return pid == 0x0268u || pid == 0x05C4u || pid == 0x09CCu ||
                   pid == 0x0CE6u || pid == 0x0DF2u;
        case 0x057Eu: // Nintendo Switch Pro / Joy-Con por cable
            return pid == 0x2009u || pid == 0x2006u || pid == 0x2007u ||
                   pid == 0x0330u || pid == 0x0337u;
        case 0x28DEu: // Valve Steam Controller por cable
            return pid == 0x1102u;
        case 0x0F0Du: // Hori (incluye HORI PAD 3 TURBO)
        case 0x20D6u: // PowerA (incluye dongle RF PS3 20D6:576D, #60)
        case 0x24C6u: // PowerA alternativo
        case 0x2DC8u: // 8BitDo
        case 0x2563u: // Brook / ShanWan
        case 0x0E6Fu: // PDP
        case 0x0738u: // Mad Catz
        case 0x1532u: // Razer
        case 0x20BCu: // EasySMX / BETOP
        case 0x11C1u: // EasySMX
        case 0x2F24u: // EasySMX / terceros
        case 0x37D7u: // Flydigi V2
        case 0x0C12u: // ZeroPlus / Brook
        case 0x0925u: // adaptadores PS1/PS2
        case 0x0810u: // adaptadores PS1/PS2
        case 0x0E8Fu: // GreenAsia PS1/PS2
        case 0x1BADu: // mandos Xbox de terceros
            return true;
        default:
            return UsbFilter_IsRaphnetWii(vid, pid);
    }
}

bool UsbFilter_AicMayBeRunning(u16 vid, u16 pid, u8 devClass) {
    return vid == 0x368Bu && pid == 0x8D81u && devClass != 0x08u;
}

bool UsbFilter_IsAicSemiStorage(u16 vid, u16 pid, u8 devClass) {
    // AIC8800D80 / AICSemi combos que enumeran como unidad CD-ROM/Mass Storage
    // antes de un mode-switch de PC (issue #38).
    if (vid == 0x368Bu && pid == 0x8D81u) {
        return (devClass == 0x08u || devClass == 0x00u || devClass == 0xEFu);
    }
    if (vid == 0xA69Cu &&
        (pid == 0x5721u || pid == 0x5723u || pid == 0x5724u)) {
        return true;
    }
    return false;
}

bool UsbFilter_IsKnownGamepadVid(u16 vid) {
    switch (vid) {
        case 0x28DEu: // Valve Steam Controller (USB 1102 / dongle 1142)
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
        case 0x2F24u: // Flydigi / EasySMX / terceros
        case 0x37D7u: // Flydigi V2 (Apex 5/6, Vader 5, Direwolf 4 V2)
        case 0x20BCu: // EasySMX / BETOP (X05 Pro / X10 / X15 / etc.)
        case 0x11C1u: // EasySMX (11C1:9101)
        case 0x044Fu: // Thrustmaster
        case 0x046Du: // Logitech
        case 0x11C0u: // Betop / generico
        case 0x12BDu: // Gembird / generico
        case 0x12BAu: // RedOctane / Harmonix (Guitar Hero / Rock Band PS3)
        case 0x2E8Au: // RP2040 / GP2040-CE Hitbox & fightsticks
        case 0x0C12u: // ZeroPlus / Brook fightsticks
        case 0x16C0u: // V-USB / Teensy arcade PCBs
        case 0x04B4u: // Flydigi / Cypress 2.4 GHz receivers
        case 0x2E95u: // SCUF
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
    const bool isGip = false; // Handled exclusively by AmpJack GIP driver
    const bool isXid = (ifClass == 0x58u && ifSubClass == 0x42u);

    if (vid == 0x045Eu && !isGip && !isXid && ifClass != 0x03u) {
        return false; // Xbox 360/Kinect/Wi-Fi/XID no reconocido; HID y XID si pasan
    }
    // Apple USB-C/USB-A a 3.5 mm y DACs Apple: sus interfaces HID auxiliares
    // (botones en linea / jack-sense) NUNCA deben reclamarse; el audio se
    // encarga de la interfaz UAC y el HID nativo sigue libre.
    if (vid == 0x05ACu) return false;

    // Valve Steam Controller: identidad HID propietaria.
    //  - 1102 (cable): if0/if1 son teclado/raton emulados, solo if2 es el mando.
    //  - 1142 (dongle wireless): if0 es teclado emulado; if1..4 son los slots.
    //  - BLE (1106) y otros PIDs no se reclaman por esta via.
    if (vid == 0x28DEu) {
        if (ifClass != 0x03u) return false;
        if (pid == 0x1102u) return ifNumber == 2u;
        if (pid == 0x1142u) return ifNumber >= 1u && ifNumber <= 4u;
        return false;
    }
    // Clones HID del mando 360 (045E:028E/02B8): su receptor tambien declara
    // audio (jack de auriculares), pero la interfaz HID del mando debe
    // reclamarse. El mando 360 real usa la interfaz XInput nativa y no llega aqui.
    const bool x360HidPad = (ifClass == 0x03u) && Hid_IsXbox360HidPad(vid, pid);
    if (vid == 0x057Eu && pid == 0x2009u && ifNumber != 0u) return false; // Switch Pro fantasma

    // Flydigi Vader/Apex DInput: el mando completo (y el Home/Guide) esta en
    // la interfaz HID vendor 2. La interfaz 0 es un HID de configuracion que
    // hacia que el receptor se reclamara y luego se desconectara; se deja al
    // driver nativo y solo se captura la interfaz 2.
    if (vid == 0x04B4u && pid == 0x2412u && ifClass == 0x03u) {
        return (ifNumber == 2u);
    }
    // Flydigi V2 (37D7:*): expone su protocolo HID propietario en if=1 o if=2.
    if (vid == 0x37D7u && ifClass == 0x03u) {
        return (ifNumber == 1u || ifNumber == 2u);
    }

    if (devClass == 0x08u || ifClass == 0x08u) return false; // almacenamiento
    if (devClass == 0x09u || ifClass == 0x09u) return false; // hub
    if (devClass == 0xEFu && !isXinput && !isGip && ifClass != 0x03u) return false; // composite IAD
    if (devClass == 0x01u || ifClass == 0x01u) return false; // audio USB
    if (ifClass == 0xE0u) return false; // Bluetooth HCI
    if (isNotedAudio && !(Hid_IsXbox360HidPad(vid, pid) && ifClass == 0x03u)) {
        return false; // casco/DAC compuesto; el mando 360 por HID si se reclama
    }

    if (isXinput) {
        // UsbdSecPatch activo hace que el sistema maneje XInput NATIVO (mandos
        // por cable, dongles oficiales, etc.). Solo reclamamos los dongles 2.4GHz
        // especificos y dongles compuestos IAD que el sistema nativo no sabe manejar.
        if (usbdSecPatchActive && !UsbFilter_Is24GHzDongle(vid, pid, devClass)) return false;
    } else if (!isGip && !isXid) {
        if (ifClass != 0x03u) return false; // solo HID
    }

    if (!isXinput && !isGip && !isXid) {
        if (x360HidPad) return true; // mando 360 por HID (receptor clon)
        const bool isKbm = ((ifSubClass == 0x01u || ifSubClass == 0x00u) &&
                            (ifProtocol == 0x01u || ifProtocol == 0x02u));
        if (isKbm) {
            return keyboardMouse;
        }
        const bool raphnetWii = UsbFilter_IsRaphnetWii(vid, pid);
        const bool known = raphnetWii || UsbFilter_IsKnownGamepadVid(vid);
        if (!known && !genericMode) return false;
        // Las demas interfaces HID de raphnet son de configuracion: serian un mando fantasma.
        if (raphnetWii && ifNumber != 0u && !genericMode) return false;
        // Dongles 2.4GHz multi-interfaz (ej. GameSir Cyclone 2 0x3537:0x100B)
        // exponen XInput/gamepad en if=0 y una interfaz HID vendor/config secundaria
        // en if!=0; no reclamar interfaces HID secundarias evita duplicar el mando.
        if (ifNumber != 0u && UsbFilter_Is24GHzDongle(vid, pid, 0u)) {
            return false;
        }
        if (ifSubClass != 0x00u && ifSubClass != 0x01u) {
            if (!genericMode) return false;
        }
    }

    return true;
}
