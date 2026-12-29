# AnyLink 360 v6.0.0

**Tested so far on one console:** an RGH with Aurora and an AIC8800D80 Wi-Fi + Bluetooth adapter. Keep a copy of your files before updating. [5.3.0](https://github.com/Tupapa2712/AnyLink360/releases/tag/v5.3.0) is still available.

## Added on December 29

This build replaces the first 6.0.0 files. **Already on 6.0.0?** Go to **Settings → UPDATE (GITHUB) → UPDATE EVERYTHING**, or use the new Windows installer, and restart.

- **Turn plugins on and off from the Manager:** **Settings → CONSOLE PLUGINS** shows each slot of `launch.ini` (or `pploader.ini`) and turns any plugin off or on again, not only AnyLink. It asks first, keeps a copy of the file and applies when you restart. If you turn AnyLink off, you need an Xbox 360 controller to turn it on again. A `launch.ini` in flash memory is shown but not changed.
- **Simplified Chinese (简体中文)** in the Manager, the Guide panel and the plugin messages. Console pop-ups use the console's own font, so they appear in Traditional Chinese unless the console is set to Simplified Chinese. The on-screen keyboard types Latin letters only, and the Windows installer is not in Chinese.
- **Fixed:** long texts in the update, install and firmware screens had their lines too close together, in every language.

## New since 5.3.0

Everything in this list is new. Except for Wi-Fi with the AIC8800D80, treat it as **still being tested**.

**Controllers**
- Automatic button mapping for 381 more models, and a "press each button" assistant.
- Classic Controller and Classic Controller Pro on the Wii Remote, the Wii U Pro Controller, and all four ports of the GameCube adapter (5.3 used only the first). The Wii Remote can also be held sideways.
- The controller test screen now shows a drawing of your controller.
- Per-game profiles.
- Vibration reworked: it retries instead of giving up, and Bluetooth pads keep vibrating as long as the game asks.
- Rock Band 4 guitars for Xbox One ([PR #69](https://github.com/Tupapa2712/AnyLink360/pull/69), by NinjaStyle82). Calibration for wheels and pedals.
- The PowerA PS3 receiver `20D6:576D` should now vibrate ([#60](https://github.com/Tupapa2712/AnyLink360/issues/60)). The 5.3 notes said it was fixed; it was not.
- Wired Xbox 360-mode pads that connect but do not respond, such as Flydigi Vader 4 Pro and Direwolf 4 ([#38](https://github.com/Tupapa2712/AnyLink360/issues/38), [#40](https://github.com/Tupapa2712/AnyLink360/issues/40)): the console rejected their longer reports; now it accepts them (dashboard 17559 only).
- Flydigi in DInput mode: battery level, and a complete vibration command by cable.
- Switch-mode pads: the start-up is always completed, and a simpler one is tried if the pad keeps dropping.

**Manager and Guide**
- Redesigned Guide panel with tabs for sound, microphone, Bluetooth and Wi-Fi.
- An updater that installs everything and can go back to the previous version.
- Bluetooth and Wi-Fi assistants, step by step.
- Backup of your settings to a USB stick.
- Restart a device without unplugging it.
- On-screen keyboard, new sounds, and screens that fit 4:3 and SD televisions.
- Problem report with a QR code. Nothing is sent by itself.
- New artwork for Aurora and other dashboards. Your own Aurora screenshots are kept.
- Safe start: after two starts in a row that do not finish, AnyLink starts without its drivers.

**Connections**
- **Wi-Fi with a USB adapter** (Realtek, MediaTek, AIC8800D80). Off by default. Confirmed on a console only with the AIC8800D80: it connects on 5 GHz, starts with the adapter already plugged in, and works together with its Bluetooth.
- Internet from an Android phone by USB cable. Off by default.
- Devices already plugged in at power on (USB sound cards, receivers, original Xbox pads) are offered to the console again once, instead of waiting for you to replug them.
- More Bluetooth adapters are tried, including dual Bluetooth + Wi-Fi ones.
- Keyboard and mouse: invert X, and direct aim for some offline games (off by default).

**Other changes**
- Cloud Gaming Mode has a new **one time** option: only the next start is a cloud start.
- "Remove incompatible plugins" now starts **off** in the installers.
- One language setting now rules the plugin and the Manager (8 languages).

## Experimental and off by default

Wi-Fi, phone internet, direct aim, shake and tilt on the Wii Remote, and Cloud Gaming Mode are off until you turn them on. Peer Pressure support is experimental.

## Update from 5.3

No clean install needed. First copy to your PC: `launch.ini` (or `pploader.ini`), `AnyLink360.xex` and the `Apps\AnyLink 360` folder. If Cloud Gaming Mode is on, turn it off and restart.

**Way 1: Windows installer (recommended).** It changes everything at once, keeps a copy and can go back.
1. Open `AnyLink360_Installer.exe` 6.0 and press **Next >**.
2. Choose your console drive or FTP and press **Next >**.
3. Leave the slots as they are and press **Next >**.
4. If it shows **What is going to change**, press **Install**.
5. Restart the console.

**Way 2: from the 5.3 Manager** (needs internet).
1. **Settings → ACTUALIZAR (GITHUB)** and press **A**. (That line is in Spanish in every language.)
2. Wait until the 6.0 Manager opens. Restart the console and open the Manager again.
3. If it says **ANYLINK 360 IS INCOMPLETE**, press **A**. If not, go to **Settings → UPDATE (GITHUB) → UPDATE EVERYTHING**.
4. Restart the console.

Step 1 has no 6.0 backup or "go back": keep your own copy.

**Stays:** settings, paired controllers, button remaps, keyboard and mouse profiles, other plugins. **Starts empty:** Wi-Fi networks, per-game profiles, new mappings.

**Check:** the Manager says **PLUGIN ACTIVE** and **Settings → UPDATE (GITHUB)** shows **v6.0.0**. Your controller works in the dashboard and in a game.

**If something goes wrong:** use **Go back to the previous version** (installer, second screen; or in the Manager's update screen). If the console does not start well, hold **LB + RB** while it starts, or remove the AnyLink line from `launch.ini` from your PC.

## Cloud gaming: turn the console off afterwards

With Cloud Gaming Mode on, AmpJack and Bluetooth audio are not available. **When you finish playing, turn the console off completely. Do not go straight back to the dashboard: it can end in a red light.** This is not fixed.

## Known problems

- **Wi-Fi is slow: about 5 Mbps download**, also on 5 GHz, measured with the AIC8800D80 (the same console gets about 24 Mbps by cable). Use a cable for big downloads.
- An AIC8800D80 that is already plugged in at power on may not be found if another USB device on the same controller starts after it. Unplug it and plug it in again.
- Reboots or freezes reported with 5.x ([#59](https://github.com/Tupapa2712/AnyLink360/issues/59), [#67](https://github.com/Tupapa2712/AnyLink360/issues/67), [#68](https://github.com/Tupapa2712/AnyLink360/issues/68)): some things were corrected, but the cause is not confirmed.
- Peer Pressure reports ([#64](https://github.com/Tupapa2712/AnyLink360/issues/64)): partly addressed.
- ShanWan `2563:0555` does not work by default ([#53](https://github.com/Tupapa2712/AnyLink360/issues/53)). To try the fix, set `usbd_cfglen_patch=1` in `config.ini` and restart. It changes how the console reads USB devices that fail at first, so turn it off if anything gets worse.
- The Wi-Fi password is saved on the console without encryption.

Devices and their status: [README](README.md#compatibility) and [COMPATIBILITY.md](COMPATIBILITY.md).

## Why this exists

I am a person like anyone else, not a professional programmer. I am a games console enthusiast, and I love the Xbox 360 because it was my first console as a kid. I recently bought one again. It had the red light and was about to be recycled; a resistor fixed it. Then I wanted to squeeze every feature I could out of it with AI, because I feel the sky is the limit. This console can do much more, and it is really cool to develop for it.

I am happy that people are testing the app and giving me their opinions and support. I also need money to keep supporting it: without it I cannot go on.

☕ **https://ko-fi.com/tupapa2712**

## Credits

Created by `Tupapa2712` and `Roasted-Codes`, maintained by `Tupapa2712`. Thanks to everyone who sent logs and analysis; names in [CREDITS.md](CREDITS.md#reports-logs-and-analysis).

[AmpJack](https://github.com/Roasted-Codes/AmpJack), [CUsbEnet](https://github.com/proferabg/CUsbEnet), [NetUsb360](https://github.com/marcusisdahl/NetUsb360) (USB Ethernet, and the kernel network facts behind AnyLink's own Wi-Fi bridge, no code copied into it), [X360Remap](https://github.com/HB-Agadir/x360remap) (direct aim, GPL-3.0), [Xenia Canary Mousehook](https://github.com/marinesciencedude/xenia-canary-mousehook) (camera data), [pploader](https://github.com/proferabg/pploader), [QR Code generator](https://github.com/nayuki/QR-Code-generator) (Project Nayuki), NinjaStyle82 ([PR #69](https://github.com/Tupapa2712/AnyLink360/pull/69)), [hiddriver360](https://github.com/EinTim23/hiddriver360) (EinTim23; [PR 123](https://github.com/EinTim23/hiddriver360/pull/123) by armabpnewhavenboi), shakyitunes ([#53](https://github.com/Tupapa2712/AnyLink360/issues/53)), Linux hid-bigbenff (Hanno Zulla), [SDL](https://github.com/libsdl-org/SDL) and [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) (zlib), [RetroBat](https://github.com/RetroBat-Official) and Batocera (idea of the mapping assistant; no code or data), [PlasticBand](https://github.com/TheNathannator/PlasticBand) (TheNathannator, CC BY-SA 4.0), [raphnet](https://www.raphnet.net/), [WiiBrew](https://wiibrew.org/wiki/Wiimote) and [HarissaCube](https://github.com/kernel64/HarissaCube) (facts only), HG-ERIK (ideas, reimplemented), [Blue360](https://github.com/sebastian09781/Blue360), [hostap / wpa_supplicant](https://w1.fi/) (Jouni Malinen and contributors, BSD-3-Clause) and [wireless-regdb](https://git.kernel.org/pub/scm/linux/kernel/git/wens/wireless-regdb.git) (ISC), test data from [Wireshark](https://gitlab.com/wireshark/wireshark), [FreeBSD](https://cgit.freebsd.org/src/tree/tools/regression/net80211/ccmp/test_ccmp.c) (Sam Leffler) and [hashcat](https://github.com/hashcat/hashcat), [rtw88](https://github.com/lwfinger/rtw88) (Realtek Corporation; Yan-Hsuan Chuang, Ping-Ke Shih, Larry Finger, Sascha Hauer, Bitterblue Smith, Martin Blumenstingl, Jernej Skrabec, Hans Ulli Kroll, Fiona Klute, Luka Gejak, Michael Straube and contributors; BSD-3-Clause option), [mt76](https://github.com/openwrt/mt76) (Felix Fietkau, Lorenzo Bianconi, Stanislaw Gruszka, MediaTek and contributors; BSD-3-Clause-Clear), adapter firmware from [linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git), [aic8800](https://github.com/radxa-pkg/aic8800) (AICSemi and Radxa, license unclear; its firmware is in the package, redistribution license unclear), and for the AIC8800 mode switch [olamellberg](https://github.com/olamellberg/AIC8800D80) (Ola Mellberg, MIT), [shenmintao](https://github.com/shenmintao/aic8800d80), [wilodxd](https://github.com/wilodxd/aic8800d81-linux-bluetooth) and the [Olimex guide](https://www.olimex.com/Products/USB-Modules/WiFi/USB-WIFI6-5G/resources/AICSemi-a69c-8d81-Olimage-guide.pdf). Full list in [README.md](README.md#credits) and [docs/THIRD_PARTY_NOTICES.txt](docs/THIRD_PARTY_NOTICES.txt).
