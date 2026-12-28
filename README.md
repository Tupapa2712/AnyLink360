# AnyLink 360

<img width="2720" height="1530" alt="AnyLink 360" src="https://github.com/user-attachments/assets/0f303d99-6baa-4a81-a53d-0f3ac74b238a" />

AnyLink 360 is a plugin that lets you use today's controllers, headsets, keyboards, mice and network adapters on your Xbox 360.

You need a modded console: **RGH / JTAG**, **ABadAvatar + XeUnshackle**, or **Peer Pressure** (experimental). It works alongside dashboards such as Aurora, Omni 360 or FSD 3.

**Download:** https://github.com/Tupapa2712/AnyLink360/releases/latest

> **Version 6.0 is new.** So far it has been tested on one console: an RGH with Aurora and an AIC8800D80 Wi-Fi + Bluetooth adapter. Most of the other new features have no confirmation yet. Keep a copy of your files before updating. If you want the version people have already been using, take [5.3.0](https://github.com/Tupapa2712/AnyLink360/releases/tag/v5.3.0).

## What it does

- Bluetooth, USB and 2.4 GHz controllers, with vibration on the supported models.
- Headsets and speakers: Bluetooth, USB (also 5.1 / 7.1) and the headset jack of Xbox One pads.
- Keyboard and mouse.
- Wired internet through a USB network adapter.
- A Manager app on the console to set everything up, in English, Spanish, Portuguese, French, Russian, Polish and German.

## New in 6.0 (still being tested)

- **Wi-Fi with a USB adapter.** Off until you turn it on.
- **Redesigned Guide panel** with tabs for sound, microphone, Bluetooth and Wi-Fi.
- **Automatic button mapping** for many more controllers, and a "press each button" assistant.
- **More Nintendo controllers:** the Classic Controller and Wii U Pro, and all four ports of the GameCube adapter.
- **An updater that installs everything** and can take you back to the previous version.
- The **controller test screen** now shows a drawing of your controller.
- **Per-game profiles**, and backup of your settings to a USB stick.
- **Pairing and Wi-Fi assistants**, step by step.
- **Internet from your Android phone** by USB cable. Off until you turn it on.
- A Manager that fits 4:3 and SD screens, with new sounds.
- **New artwork** for Aurora and other dashboards.
- **Safe start:** after two console starts in a row that do not finish, AnyLink starts without its drivers.

Full list: [release notes](RELEASE_NOTES_v6.0.md).

## Install

**Only one of these three.** Remove other controller, Bluetooth, USB audio or USB network plugins first (both installers can do it for you).

### A. Windows installer (recommended)

1. Open `AnyLink360_Installer.exe` on Windows 10 or 11 (64-bit) and press **Next >**.
2. Choose your console drive (connected to the PC) or FTP, and press **Next >**.
3. Pick the plugin slot (leave the suggested one) and press **Next >**.
4. Restart the console.

### B. Only the console

1. Copy `AnyLink360_Manager.xex` to the console and open it.
2. Follow the assistant and choose **Install**.
3. Restart the console. The Manager is now in `Apps\AnyLink 360 Manager\`.

### C. By hand

1. Rename the plugin for your console to `AnyLink360.xex`:
   - RGH / JTAG: `AnyLink360_RGH.xex`
   - XeUnshackle: `AnyLink360_XeUnshackle.xex`
   - Peer Pressure: `AnyLink360_PeerPressure.xex`
2. Copy it to the root of your drive (`Hdd1:\`, or `Usb0:\` without a hard drive). Peer Pressure: `Hdd1:\PeerPressure\`.
3. Extract `AnyLink360_Manager_v6.0.zip` to the root of the same drive.
4. Add it to a free line in `launch.ini`: `plugin1 = Hdd:\AnyLink360.xex`
   - XeUnshackle reads `launch.ini` from the exploit USB stick.
   - Peer Pressure uses `pploader.ini` instead: `Plugin1 = Hdd:\PeerPressure\AnyLink360.xex`
5. Restart, open the Manager and go to **Settings → UPDATE (GITHUB) → UPDATE EVERYTHING** to get the adapter files.

## Update from 5.3

You do not need a clean install.

**Before you start**, copy to your PC: `launch.ini` (or `pploader.ini`), `AnyLink360.xex` and the `Apps\AnyLink 360` folder. If Cloud Gaming Mode is on, turn it off and restart.

### Way 1: Windows installer (recommended)

It changes everything at once, keeps a copy of what you had, and can go back.

1. Open `AnyLink360_Installer.exe` 6.0 and press **Next >**.
2. Choose your console drive or FTP and press **Next >**.
3. Leave the slots as they are and press **Next >**.
4. If it shows **What is going to change**, press **Install**.
5. When it says it is done, restart the console.

### Way 2: from the 5.3 Manager

Needs internet on the console.

1. Open your 5.3 Manager. Go to **Settings → ACTUALIZAR (GITHUB)** and press **A**. (That line is in Spanish in every language.)
2. Wait. It updates the plugin and the Manager, and the 6.0 Manager opens.
3. Restart the console and open the Manager again.
4. If it says **ANYLINK 360 IS INCOMPLETE**, press **A**. If not, go to **Settings → UPDATE (GITHUB) → UPDATE EVERYTHING**.
5. Restart the console.

Step 1 has no 6.0 backup or "go back". 5.3 only leaves a `.bak` file next to the plugin and the Manager, so keep your own copy.

### What stays and what starts empty

- **Stays:** your settings, paired controllers, button remaps, keyboard and mouse profiles, and your other plugins in `launch.ini`.
- **Starts empty** (5.3 did not have them): Wi-Fi networks, per-game profiles and the new mappings.

### Check that it went well

- The Manager says **PLUGIN ACTIVE** and **Settings → UPDATE (GITHUB)** shows **v6.0.0**.
- Your usual controller works, in the dashboard and in a game.

### If something goes wrong

- **Go back:** in the installer, second screen, **Go back to the previous version**. In the Manager: **Settings → UPDATE (GITHUB) → GO BACK TO THE PREVIOUS VERSION**.
- **The console does not start well:** hold **LB + RB** while it starts. If that is not enough, remove the AnyLink line from `launch.ini` (or `pploader.ini`) from your PC.
- **No backup made by 6.0:** put back the files you copied before starting.

## Cloud gaming (GodStix / NexusPlay)

Cloud gaming only works with **Cloud Gaming Mode** turned on in the Manager (then restart). In that mode there is no AmpJack or Bluetooth audio.

**When you finish playing, turn the console off completely. Do not go straight back to the dashboard: it can end in a red light.**

## Compatibility

| Status | What it means |
|---|---|
| Works | Someone confirmed it on a real console, **with 5.3 or earlier** |
| Works with limits | Confirmed with 5.3 or earlier, with a known problem |
| Testing | AnyLink supports it, but we have no confirmation |

The AIC8800D80 Wi-Fi adapter is the exception: it was confirmed with 6.0.
| Does not work | Known not to work |

### Controllers

| Model | Connects by | Status | Note |
|---|---|---|---|
| Xbox 360 (wired or wireless) | Cable, Xbox 360 receiver | Works | |
| Xbox One / Series | Cable | Works with limits | Some Series pads froze the console |
| Xbox One / Series | Bluetooth | Testing | |
| Xbox One / Series | Xbox Wireless Adapter for Windows | Works with limits | One user had to pair it on a PC first |
| PlayStation 3 (DualShock 3, Sixaxis) | Cable, Bluetooth | Testing | Plug in by cable once to pair |
| HORI Pad 3 Turbo (PS3) | Cable | Works | |
| PlayStation 4 (DualShock 4) | Cable, Bluetooth | Works with limits | PS button problems in some menus |
| PlayStation 5 (DualSense, Edge) | Cable | Works with limits | Some disconnect on their own |
| PlayStation 5 (DualSense, Edge) | Bluetooth | Testing | |
| Switch Pro (third-party) | Cable | Works | |
| Switch Pro (Nintendo) | Cable, Bluetooth | Testing | |
| Wii Remote, with Nunchuk or Classic Controller | Bluetooth | Testing | No pointer, no MotionPlus |
| Wii U Pro Controller | Bluetooth | Testing | |
| GameCube adapter (Wii U / Switch) | USB | Testing | Up to 4 players |
| Original Xbox pads (with adapter) | USB | Testing | |
| 8BitDo, GameSir, Flydigi, EasySMX | Cable, 2.4 GHz, Bluetooth | Testing | Depends on the model and its mode |
| iPega PG-9218 (ShanWan) | 2.4 GHz | Works with limits | Takes 10 to 15 seconds after start |
| Razer, GuliKit, generic pads | Cable, 2.4 GHz, Bluetooth | Testing | |
| PowerA wireless receiver for PS3 (`20D6:576D`) | 2.4 GHz | Testing | Vibration is new |
| Fantech Revolver II | Cable | Testing | Buttons were mixed up before |
| ShanWan Twin (`2563:0555`) | 2.4 GHz | Does not work | There is an optional fix, off by default (#53) |
| Arcade sticks, guitars, drums, wheels | USB | Testing | Guitar Hero Live is not supported |
| Keyboards and mice | Cable, 2.4 GHz | Testing | |

### Headsets and sound

| Model | Connects by | Status | Note |
|---|---|---|---|
| Bluetooth headsets and speakers | Bluetooth | Testing | |
| USB headsets and sound cards | USB | Testing | |
| C-Media USB sound card (`0D8C:0014`) | USB | Testing | In 5.3 it did not come back after a restart |
| Headset plugged into an Xbox One / Series pad | 3.5 mm | Testing | |

### Bluetooth adapters

| Model | Connects by | Status | Note |
|---|---|---|---|
| TP-Link UB500 | USB | Works | |
| TP-Link UB5A | USB | Works | |
| Realtek `2550:8761` | USB | Works | |
| CSR 4.0 and clones | USB | Works with limits | Some need to be plugged in again |
| TP-Link UB600 | USB | Testing | Was not found if plugged in before power on |
| ASUS BT500 and other Realtek, Broadcom, Intel, MediaTek | USB | Testing | |
| Barrot, Actions ATS2851, UGREEN Bluetooth 6.0 | USB | Testing | |

The UGREEN BT701 is a sound card, not a Bluetooth adapter.

### Wi-Fi adapters

Look for the chip on the box or in the seller's page. Exact IDs: [COMPATIBILITY.md](COMPATIBILITY.md#wi-fi-experimental).

| Chip inside | Connects by | Status | Note |
|---|---|---|---|
| Realtek RTL8811CU, 8821CU, 8812BU, 8822BU, 8822CU | USB | Testing | |
| Realtek RTL8812AU, 8811AU, 8821AU | USB | Testing | |
| MediaTek MT7921AU, MT7612U, MT7632U | USB | Testing | |
| AICSemi AIC8800D80 | USB | Works with limits | Confirmed with 6.0 on one RGH console. About 5 Mbps download, also on 5 GHz. No WPA3 |
| Other AIC8800, MT7902, Intel, Broadcom | USB | Does not work | |

Some Wi-Fi adapters also have Bluetooth. Both worked at once on the AIC8800D80 we tested; the others are still being tested. For big downloads, a cable is much faster. The Wi-Fi password is saved on the console **without encryption**.

### Network adapters

| Model | Connects by | Status | Note |
|---|---|---|---|
| Realtek RTL8153 | USB | Works with limits | Can hang behind a USB hub |
| ASIX AX88178, AX88179 | USB | Testing | |
| Android phone | USB cable | Testing | |

More detail per device: [COMPATIBILITY.md](COMPATIBILITY.md).

## Help

Open an issue at https://github.com/Tupapa2712/AnyLink360/issues with your console, the device, and the file `Apps\AnyLink 360\AnyLink360.log`. The Manager also has a **problem report with a QR code**.

## Why this exists

I am a person like anyone else, not a professional programmer. I am a games console enthusiast, and I love the Xbox 360 because it was my first console as a kid. I recently bought one again. It had the red light and was about to be recycled; a resistor fixed it. Then I wanted to squeeze every feature I could out of it with AI, because I feel the sky is the limit. This console can do much more, and it is really cool to develop for it.

I am happy that people are testing the app and giving me their opinions and support. I also need money to keep supporting it: without it I cannot go on.

☕ **https://ko-fi.com/tupapa2712**

## Credits

- **Created by `Tupapa2712` and `Roasted-Codes`. Maintained by `Tupapa2712`.**
- **[AmpJack](https://github.com/Roasted-Codes/AmpJack)** (`Roasted-Codes`) — Xbox controller, headset audio, and Xbox Wireless Adapter support.
- **[NetUsb360](https://github.com/marcusisdahl/NetUsb360)** (`marcusisdahl`) and **[CUsbEnet](https://github.com/proferabg/CUsbEnet)** (`proferabg`) — USB Ethernet. Their work is also the source of the kernel network facts behind AnyLink's own Wi-Fi bridge (no code copied into it).
- **[UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch)** (`InvoxiPlayGames`) — USB controller support on RGH/JTAG consoles.
- **[XInputCapsPatch](https://github.com/dispew/XInputCapsPatch)** (`dispew`) — controller detection support.
- **[hiddriver360](https://github.com/EinTim23/hiddriver360)** (`EinTim23`) — USB controller research.
- **[xone](https://github.com/dlundqvist/xone)** (`dlundqvist`) — Xbox One controller protocol reference.
- **NinjaStyle82** ([PR #69](https://github.com/Tupapa2712/AnyLink360/pull/69)) — Rock Band 4 guitar support (PDP Riffmaster and other Xbox One guitars).
- **HG-ERIK** ([Bluetooth-Only-AnyLink](https://github.com/HG-ERIK/Bluetooth-Only-AnyLink)) — ideas for keeping BLE links alive and for a QR problem report, reimplemented (no code copied).
- **[XboxTLS](https://github.com/JakobRangel/XboxTLS)** (`JakobRangel`) and **[BearSSL](https://www.bearssl.org/)** — secure updates inside the Manager.
- **[QR Code generator](https://github.com/nayuki/QR-Code-generator)** (Project Nayuki, MIT) — the QR code of the Manager's problem report.
- **[SDL](https://github.com/libsdl-org/SDL)** and **[PlasticBand](https://github.com/TheNathannator/PlasticBand)** (`TheNathannator`, CC BY-SA 4.0 documentation) — VID:PID and instrument facts, including the Xbox One guitar report. SDL's controller type table and Switch HD rumble encoding are included in modified form (zlib license).
- **[SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB)** (its contributors, zlib) — the known controller list used for automatic mapping.
- **[RetroBat](https://github.com/RetroBat-Official)** and Batocera — the idea of automatic mapping and of the "press each button" assistant; no code or data copied.
- **[raphnet](https://www.raphnet.net/)** (Raphaël Assénat) — USB IDs of its Wii adapters; facts only.
- **[WiiBrew](https://wiibrew.org/wiki/Wiimote)**, the Linux `hid-wiimote` driver and **[HarissaCube](https://github.com/kernel64/HarissaCube)** (`kernel64`) — Wii Remote protocol, Title ID and default controls; facts only.
- **[rtw88](https://github.com/lwfinger/rtw88)** (Realtek Corporation; Yan-Hsuan Chuang, Ping-Ke Shih, Larry Finger, Sascha Hauer, Bitterblue Smith, Martin Blumenstingl, Jernej Skrabec, Hans Ulli Kroll, Fiona Klute, Luka Gejak, Michael Straube and contributors; BSD-3-Clause option) — the Realtek Wi-Fi driver, ported from it.
- **[mt76](https://github.com/openwrt/mt76)** (Felix Fietkau, Lorenzo Bianconi, Stanislaw Gruszka, MediaTek and contributors, BSD-3-Clause-Clear) — the MediaTek Wi-Fi driver, ported from it.
- **[aic8800](https://github.com/radxa-pkg/aic8800)** (AICSemi and Radxa, license unclear) — USB IDs, and the AIC8800D80 firmware loading and Wi-Fi protocol; no code copied. Its firmware is included in the package (redistribution license unclear).
- **[hostap / wpa_supplicant](https://w1.fi/)** (Jouni Malinen and contributors, BSD-3-Clause) and **[wireless-regdb](https://git.kernel.org/pub/scm/linux/kernel/git/wens/wireless-regdb.git)** (ISC) — reference for Wi-Fi security and channel rules. Test data from **[Wireshark](https://gitlab.com/wireshark/wireshark)**, **[FreeBSD](https://cgit.freebsd.org/src/tree/tools/regression/net80211/ccmp/test_ccmp.c)** (Sam Leffler) and **[hashcat](https://github.com/hashcat/hashcat)**.
- **[AIC8800D80](https://github.com/olamellberg/AIC8800D80)** (Ola Mellberg, MIT), **[aic8800d80](https://github.com/shenmintao/aic8800d80)** (`shenmintao`), **[aic8800d81-linux-bluetooth](https://github.com/wilodxd/aic8800d81-linux-bluetooth)** (`wilodxd`) and the **[Olimex guide](https://www.olimex.com/Products/USB-Modules/WiFi/USB-WIFI6-5G/resources/AICSemi-a69c-8d81-Olimage-guide.pdf)** — facts about the AIC8800 mode switch.
- **[btmtk](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/tree/drivers/bluetooth/btmtk.c)** (MediaTek Inc., ISC) — MediaTek Bluetooth loader facts. **btusb** (Linux, GPL-2.0-or-later) — USB IDs and CSR clone facts only.
- **[linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git)** — adapter firmware.
- **[t240.xex / 240p Dream](https://github.com/Tupapa2712/xbox360-240p-plugin)** (`Tupapa2712`) — CRT / 240p compatibility work.
- **[Peer Pressure](https://github.com/grimdoomer/Xbox360PeerPressure)** (`grimdoomer`) and **[pploader](https://github.com/proferabg/pploader)** (`proferabg`) — softmod plugin loader support.
- **[X360Remap](https://github.com/HB-Agadir/x360remap)** (`HB-Agadir`, GPL-3.0) — direct aim engine and camera data.
- **[Xenia Canary Mousehook](https://github.com/marinesciencedude/xenia-canary-mousehook)** — original camera data (BSD-3-Clause, Ben Vanik and contributors).
- **[Blue360](https://github.com/sebastian09781/Blue360)** (`sebastian09781`, MIT) and **[bt360](https://github.com/TommyNps/bt360-main_clone_fix-1.0)** (`TommyNps`) — Bluetooth research and reference.
- **[Chakra Petch](https://github.com/m4rc1e/Chakra-Petch)** and **[Barlow](https://github.com/jpt/barlow)** (their project authors, SIL OFL 1.1) — lettering of the dashboard images. **[Aurora developer documentation](https://github.com/jrobiche/xbox360-aurora-developer-documentation)** (`jrobiche`) — asset file format; facts only, no code.
- Everyone on Reddit and GitHub who tested and sent logs. Names and the complete list: [CREDITS.md](CREDITS.md).

## License

AnyLink 360's own code is **GPL-3.0-or-later**: see [LICENSE](LICENSE). Other components keep their own licenses: [CREDITS.md](CREDITS.md) and [docs/THIRD_PARTY_NOTICES.txt](docs/THIRD_PARTY_NOTICES.txt).

Open license issue: the USB Ethernet code (from CUsbEnet / NetUsb360) is **GPL-2.0-only**, which is not compatible with GPL-3.0. Until its authors relicense it or it is rewritten, do not redistribute the combined plugin.

The Broadcom firmware, the ZEFERENCE audio presets and the AIC8800 firmware also have unsettled license terms ([CREDITS.md](CREDITS.md)).

## Disclaimer

Every console is different. **Use it at your own risk.** I am not responsible for bricked consoles, NAND damage or lost data, especially with the experimental Peer Pressure build (keep a backup USB stick).
