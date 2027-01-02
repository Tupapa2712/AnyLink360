# AnyLink 360

<p align="center"><img src="aurora_assets/banner_1024x256.png" alt="AnyLink 360: controllers, headphones, keyboard and mouse" width="100%"></p>

**Use modern controllers, headsets, keyboards, mice and network adapters on a modded Xbox 360.**

An Xbox 360 normally accepts only accessories made for it. AnyLink 360 is a free plugin that starts with the console and adds support for many others.

**[⬇ Download the latest version](https://github.com/Tupapa2712/AnyLink360/releases/latest)** · **[☕ Support the project on Ko-fi](https://ko-fi.com/tupapa2712)**

> 🚀 **New in 6.2:** much faster internet (up to **152 Mbps** by USB network cable and **96 Mbps** by 5 GHz Wi-Fi in our tests), cloud gaming without a special mode, Google Stadia controllers, Danish and many fixes. [See what is new](#new-in-62).
>
> 📶 **5 GHz Wi-Fi with a USB adapter (experimental).** Connect your Xbox 360 to your 5 GHz or 2.4 GHz home network without a cable. It is still being tested and may have errors. [See which adapters are compatible](#compatible-wi-fi-adapters).

## What you can do with it

<img src="aurora_assets/cover_front_600x849.png" alt="AnyLink 360 cover" width="240" align="right">

- **Play with other controllers:** PlayStation (from PS2 to PS5), Xbox One / Series, Switch, Wii, GameCube, Google Stadia, 8BitDo, GameSir and more, by cable, Bluetooth or 2.4 GHz receiver.
- **Use your own headset or speakers:** Bluetooth or USB.
- **Play GameCube and Wii games with their own controllers** in the [HarissaCube](https://github.com/kernel64/HarissaCube) emulator.
- **Use guitars and drums** in Guitar Hero and Rock Band.
- **Use a keyboard and mouse.**
- **Go online** with a USB network cable adapter or a USB Wi-Fi adapter, on **5 GHz** and 2.4 GHz networks (experimental).
- **Play in the cloud** with GodStix or NexusPlay: AnyLink detects them by itself.

You set everything up in the **Manager**, an app that is installed on the console. It is available in English, Spanish, Portuguese, French, Russian, Polish, German, Danish and Simplified Chinese (简体中文).

## What you need

1. **A modded Xbox 360** with one of these: RGH / JTAG, ABadAvatar + XeUnshackle, or Peer Pressure (experimental). **It does not work on an unmodified console.**
2. **The accessory you want to use.** Check [Compatibility](#compatibility) first.
3. **A USB Bluetooth adapter**, only for Bluetooth accessories. The Xbox 360 has no Bluetooth of its own.
4. **A compatible USB Wi-Fi adapter** (experimental), only if you want to connect to a 5 GHz or 2.4 GHz Wi-Fi network with AnyLink. Check the [list of compatible Wi-Fi adapters](#compatible-wi-fi-adapters) before you buy one.

## Install

**Already have AnyLink 360?** Go to [Update from 5.3 or earlier](#update-from-53-or-earlier).

Copy your `launch.ini` (or `pploader.ini`) to your PC first. Then choose **one** way.

### From a Windows PC (recommended)

1. Download `AnyLink360_Installer.exe` from the [latest release](https://github.com/Tupapa2712/AnyLink360/releases/latest) and open it (Windows 10 or 11, 64-bit).
2. Choose where AnyLink goes:
   - **Drive:** the console's USB stick or hard drive, connected to your PC.
   - **FTP:** type the console's IP address, and the FTP user and password of your dashboard. The console must be on, with FTP enabled.
3. Keep the suggested plugin slot and finish the installation.
4. Restart the console.

### Without internet, from the console

`AnyLink360_Manager_v6.2.zip` has everything: the Manager, the plugins for every console type and the firmware.

1. Download it from the [latest release](https://github.com/Tupapa2712/AnyLink360/releases/latest) and extract it to the root of the console's drive (`Hdd1:\`, or `Usb0:\` without a hard drive). Keep the folders as they are.
2. On the console, open **AnyLink 360 Manager** (`Apps\AnyLink 360 Manager\default.xex`) and choose **Install**, with **LOCAL FILES (OFFLINE)** as the source.
3. Pick your console type and the drive, install and restart the console.

### With internet, from the console

1. Download `AnyLink360_Manager.xex` and copy it to the console. The console needs internet.
2. Open it, follow the assistant and choose **Install**.
3. Restart the console.

### After installing

Open **AnyLink 360 Manager** on the console. It should say **PLUGIN ACTIVE**. Connect your accessory, or use the Bluetooth or Wi-Fi assistant. Wi-Fi is off until you turn it on.

If you use other controller, Bluetooth, USB audio or USB network plugins, remove them: they can conflict with AnyLink. The installer and the Manager can do it for you, and in **Settings → CONSOLE PLUGINS** you can turn any plugin off and on again.

<details>
<summary><b>Install by hand (no internet needed)</b></summary>

1. Extract `AnyLink360_Manager_v6.2.zip` to the root of your drive (`Hdd1:\`, or `Usb0:\` without a hard drive). It has all the files, firmware included.
2. In `Apps\AnyLink 360 Manager`, take the plugin for your console:
   - RGH / JTAG: `AnyLink360_RGH.xex`
   - XeUnshackle: `AnyLink360_XeUnshackle.xex`
   - Peer Pressure: `AnyLink360_PeerPressure.xex`
3. Copy it to the root of the same drive with the name `AnyLink360.xex`. For Peer Pressure, copy it to `Hdd1:\PeerPressure\`.
4. Add it to a free plugin line:
   - RGH / JTAG, in `launch.ini`: `plugin1 = Hdd:\AnyLink360.xex`
   - XeUnshackle: the same, in the `launch.ini` of the exploit USB stick.
   - Peer Pressure, in `pploader.ini`: `Plugin1 = Hdd:\PeerPressure\AnyLink360.xex`
   - If AnyLink is on a USB drive, write `Usb:` instead of `Hdd:`.
5. Restart the console.

</details>

## Update from 5.3 or earlier

> **Already on 6.0 or 6.1?** Open the Manager, go to **Settings → UPDATE (GITHUB) → UPDATE EVERYTHING** and restart. Or run the new Windows installer. The steps below are for older versions.

**Already have AnyLink 360 on your console?** You do not need a clean install, and your settings stay.

**First**, copy these to your PC: `launch.ini` (or `pploader.ini`), `AnyLink360.xex` and the `Apps\AnyLink 360` folder. If Cloud Gaming Mode is on, turn it off and restart.

### From the Manager on your console

The console needs internet. **The update has two parts: do not stop after the first one.**

1. Open your current **AnyLink 360 Manager** and go to **Settings → ACTUALIZAR (GITHUB)**. That line is in Spanish in every language. Press **A**.
2. Wait. The plugin and the Manager are updated, and the 6.2 Manager opens.
3. **Restart the console** and open the Manager again.
4. Install the remaining files:
   - If it says **ANYLINK 360 IS INCOMPLETE**, press **A**.
   - If it does not, go to **Settings → UPDATE (GITHUB) → UPDATE EVERYTHING**.
5. **Restart the console** once more. The Manager should say **PLUGIN ACTIVE**, and **Settings → UPDATE (GITHUB)** should show **v6.2.0**.

The first part does not save a version to go back to, so keep the copy you made.

These steps are for the 5.3 Manager. If yours is older and something looks different, use the Windows installer.

### From a Windows PC

Run `AnyLink360_Installer.exe` 6.2 and follow the [installation steps](#from-a-windows-pc-recommended). It updates everything at once and can go back to the previous version.

## New in 6.2

### 🚀 Faster internet

| Speed test in the Manager, same console | Before | 6.2 |
|---|---|---|
| USB network cable adapter (RTL8153) | 24 Mbps | **130 to 152 Mbps** |
| 5 GHz Wi-Fi (AIC8800D80) | about 5 Mbps | **96 Mbps** |

In real use, a 9 GB game download in GodStix takes about 30 minutes by 5 GHz Wi-Fi. Your results depend on your adapter, router and internet connection. The cable improvement is for downloads inside the Manager. The Wi-Fi improvement is for the whole console, with every compatible adapter.

### ☁️ Cloud gaming without a special mode

AnyLink detects GodStix and NexusPlay by itself. There is nothing to turn on, and Cloud Gaming Mode is no longer in the Manager. Tested with GodStix, 5 GHz Wi-Fi and Bluetooth audio at the same time.

### 🎮 Controllers and sound

- **Google Stadia** by Bluetooth, **Flydigi Vader 4 Pro** by Bluetooth and wired **Switch Pro style** controllers that connected without buttons or kept disconnecting.
- Newer Bluetooth controllers that did not appear with some adapters.
- PS4 and PS5: they turn off sooner after the console, and the touchpad can be the Guide button. Vibration goes up to 200 %.
- Bluetooth speakers and headphones that showed "Error" when connecting.

We do not have all these devices. If you have one, [tell us](#help) how it goes.

### 🛠 Also new

- The console's clock sets itself from the internet, so updates no longer fail with "Error 54".
- 2.4 GHz Wi-Fi: no more false "wrong password", and it connects the first time more often.
- Choose which dashboard opens when you leave the Manager.
- **Danish**, the ninth language.
- The Manager's FTP works: port 2121, while the Manager is open, only from your home network.
- The plugin uses less memory than 6.1, with more features.

## New in 6.1

### 🔌 Turn plugins on and off from the Manager

Open **Settings → CONSOLE PLUGINS** to see the plugins in each slot of your `launch.ini` (or `pploader.ini`) and turn any of them off, not only AnyLink. No PC and no DashLaunch needed.

- It asks before it changes anything and keeps a copy of the file. You can turn the plugin on again on the same screen.
- The change applies when you restart the console.
- If you turn AnyLink off, keep an Xbox 360 controller at hand: the others will not work until you turn it on again.
- A `launch.ini` in the console's internal flash memory is shown, but it cannot be changed from there.

### 🇨🇳 Simplified Chinese

The Manager and the plugin are now also in Chinese: **Settings → Language → 简体中文**. Console pop-up messages use the console's own font, so they appear in Traditional Chinese unless the console itself is set to Simplified Chinese. The on-screen keyboard types Latin letters only, and the Windows installer is not in Chinese.

### Fixed

Long texts in the update, install and firmware screens had their lines too close together, in every language.

## New in 6.0

### 📶 5 GHz Wi-Fi (experimental)

> ⚠️ **This feature is still experimental and subject to trial and error.** It may fail, disconnect or not work with your adapter or network. If something goes wrong, [tell us](#help): your report helps to improve it.

The big news in 6.0. Plug in a compatible USB Wi-Fi adapter, open **WI-FI** in the Manager, turn it on and choose your network. It works with 5 GHz and 2.4 GHz networks. Check that your adapter is in the [list of compatible Wi-Fi adapters](#compatible-wi-fi-adapters).

### 🎮 Wii and GameCube controllers for the HarissaCube emulator

- Play in [HarissaCube](https://github.com/kernel64/HarissaCube), the GameCube and Wii emulator for the Xbox 360, with a **Wii Remote** (alone, with Nunchuk or with Classic Controller), a **Wii U Pro Controller** or **GameCube controllers**.
- AnyLink recognizes the emulator and sets the buttons by itself. Shaking the Wii Remote also counts as a button.
- Up to **four GameCube controllers** with one Wii U / Switch adapter.
- You can hold the Wii Remote upright or sideways, and choose it in the Manager.
- The Wii Remote pointer and MotionPlus do not work yet.

### 🎸 Guitars, drums and wheels

- **Rock Band 4 guitars for Xbox One:** PDP Riffmaster, PDP Jaguar and Mad Catz Stratocaster, with solo frets, whammy and tilt.
- **PlayStation 3 and Wii guitars and drums** with a USB receiver: the game now sees them as a guitar or drums, not as a normal controller.
- **Wheels and pedals:** they are recognized as a wheel, and you can calibrate them in the Manager.
- Guitar Hero Live guitars are not supported.

### Compared with earlier versions

| | 5.3 and earlier | 6.0 to 6.2 |
|---|---|---|
| **Internet** | USB network cable adapter | Also **5 GHz and 2.4 GHz Wi-Fi** by USB (experimental), and an Android phone by USB cable. Much faster in 6.2 |
| **Controllers** | Known models | Automatic buttons for 381 more models, and an assistant for the rest |
| **Nintendo** | One GameCube controller per adapter | Four GameCube controllers, Wii Classic Controller and Wii U Pro |
| **HarissaCube emulator** | No special support | Automatic buttons for Wii and GameCube controllers |
| **Guitars and drums** | Seen as a normal controller | Seen as a guitar or drums, plus Rock Band 4 guitars for Xbox One |
| **Settings** | The same for every game | A profile for each game, and backup to a USB stick |
| **Cloud gaming** | Special mode and restart | New in 6.2: detected by itself |
| **Console plugins** | Edit `launch.ini` by hand | Since 6.1: see them and turn them on or off in the Manager |
| **Languages** | 7 | 9, with Simplified Chinese and Danish |
| **Updates** | Plugin and Manager | Everything at once, and you can go back |
| **If the console does not start** | Remove the plugin from a PC | Safe start after two failed starts |

**6.2 is new.** So far it has been tested on one console: a JTAG with an RTL8153 network adapter, an AIC8800D80 Wi-Fi adapter and a TP-Link UB500. Many fixes still need confirmation. If you prefer an earlier version, use [6.1.0](https://github.com/Tupapa2712/AnyLink360/releases/tag/v6.1.0), [6.0.0](https://github.com/Tupapa2712/AnyLink360/releases/tag/v6.0.0) or [5.3.0](https://github.com/Tupapa2712/AnyLink360/releases/tag/v5.3.0).

Full list of changes: [6.2](RELEASE_NOTES_v6.2.md), [6.1](RELEASE_NOTES_v6.1.md) and [6.0](RELEASE_NOTES_v6.0.md).

## Compatibility

### Controllers

| Controller | Connects by | Status |
|---|---|---|
| **Xbox 360** | Cable, Xbox 360 wireless receiver | Works |
| **Xbox One / Series X\|S** | Cable, Bluetooth, Xbox Wireless Adapter for Windows | Works |
| **PlayStation 2** (DualShock 2), with a PS2 to USB adapter | USB | Works |
| **PlayStation 3** (DualShock 3, Sixaxis) | Cable, Bluetooth | Works. Plug it in by cable once to pair it |
| **PlayStation 4** (DualShock 4) | Cable, Bluetooth | Works |
| **PlayStation 5** (DualSense, DualSense Edge) | Cable, Bluetooth | Works |
| **Nintendo Switch Pro** | Cable, Bluetooth | Works |
| **Wii Remote**, alone or with Nunchuk or Classic Controller | Bluetooth | Works. No pointer and no MotionPlus |
| **Wii U Pro Controller** | Bluetooth | Works |
| **GameCube**, with the Wii U / Switch adapter | USB | Works, up to 4 players |
| **Original Xbox**, with an adapter | USB | Works |
| **Google Stadia** | Bluetooth | New in 6.2. Waiting for confirmation |
| **8BitDo** | Cable, 2.4 GHz, Bluetooth | Works |
| **GameSir** | Cable, 2.4 GHz, Bluetooth | Works |
| **Flydigi, EasySMX, Razer, GuliKit, iPega** and other brands | Cable, 2.4 GHz, Bluetooth | Works. The connection depends on the model |
| **Guitars and drums** (PS3, Wii, Rock Band 4 for Xbox One) | USB | New in 6.0. No Guitar Hero Live |

There are many models and firmware versions. If yours gives you trouble, [open an issue](https://github.com/Tupapa2712/AnyLink360/issues) so it can be looked at. Models with open reports are in [Known reports](COMPATIBILITY.md#known-reports).

### Other devices

| Device | Status |
|---|---|
| Bluetooth and USB headsets, keyboards and mice | Works |
| TP-Link UB500 and UB5A Bluetooth adapters | Works |
| Realtek and ASIX network cable adapters | Works. Better without a USB hub |
| Wi-Fi adapters | See the list below |

### Compatible Wi-Fi adapters

**Wi-Fi is experimental: still being tested, and it may have errors.** What matters is the **chip inside**, not the brand. Look for it on the box or on the seller's page. All of these support 5 GHz and 2.4 GHz.

| Chip | Status |
|---|---|
| **AICSemi AIC8800D80** | **Works**: confirmed on a console with 5 GHz at 96 Mbps, and with its Bluetooth on at the same time. No WPA3 |
| **Realtek** RTL8811CU, RTL8821CU, RTL8812BU, RTL8822BU, RTL8822CU | Testing |
| **Realtek** RTL8811AU, RTL8812AU, RTL8821AU | Testing |
| **MediaTek** MT7921AU, MT7612U, MT7632U | Testing |
| Other AIC8800 chips, MediaTek MT7902, Intel, Broadcom, and any chip not listed | Not compatible |

Your network must be open or use WPA2 or WPA3. WEP, WPA and TKIP do not work. [Exact USB IDs](COMPATIBILITY.md#wi-fi-experimental).

**[See the full list, with exact models](COMPATIBILITY.md).**

## Good to know

- **Cloud gaming (GodStix / NexusPlay):** nothing to turn on since 6.2. If the console misbehaves after you leave, turn it off completely and then on again.
- **Use one network adapter at a time.** A USB Wi-Fi adapter and a USB network cable adapter in the same pair of USB ports can disconnect each other. If you want both plugged in, put one at the front and one at the back.
- **Aurora's FTP does not open with a USB network adapter?** Close Aurora and open it again.
- **Wi-Fi password:** it is saved on the console without encryption.
- **The console does not start well?** Hold **LB + RB** while it starts. If that is not enough, remove the AnyLink line from `launch.ini` (or `pploader.ini`) on your PC.
- **Go back:** both the Windows installer and the Manager have **Go back to the previous version**.

## Help

[Open an issue](https://github.com/Tupapa2712/AnyLink360/issues) with your console type, the exact accessory, and the file `Apps\AnyLink 360\AnyLink360.log`.

## ☕ Support the project

I am not a professional programmer. The Xbox 360 was my first console as a kid, and I make AnyLink 360 with the help of AI to get everything I can out of it.

**Has AnyLink 360 helped you?** Or would you like to see more projects and software for the Xbox 360 and other consoles, such as the PS3 and the Wii? **Please consider a donation.** It is what lets me keep going:

### [☕ Donate on Ko-fi: ko-fi.com/tupapa2712](https://ko-fi.com/tupapa2712)

## Credits

Created by `Tupapa2712` and `Roasted-Codes`. Maintained by `Tupapa2712`.

AnyLink is built on the work of many projects, among them [AmpJack](https://github.com/Roasted-Codes/AmpJack), [CUsbEnet](https://github.com/proferabg/CUsbEnet), [NetUsb360](https://github.com/marcusisdahl/NetUsb360), [UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch), [XInputCapsPatch](https://github.com/dispew/XInputCapsPatch), [X360Remap](https://github.com/HB-Agadir/x360remap), [rtw88](https://github.com/lwfinger/rtw88) and [mt76](https://github.com/openwrt/mt76). Thanks also to everyone who tested it and sent logs. **[Full credits](CREDITS.md)**.

## License and disclaimer

AnyLink 360's own code is [GPL-3.0-or-later](LICENSE). Other parts keep their own licenses, and some have open questions: the USB Ethernet code is GPL-2.0-only, which is not compatible with GPL-3.0, so **do not redistribute the combined plugin** until that is resolved. The Broadcom and AIC8800 firmware and the ZEFERENCE audio presets are also unsettled. Details in [CREDITS.md](CREDITS.md) and [third-party notices](docs/THIRD_PARTY_NOTICES.txt).

**Use it at your own risk.** I am not responsible for bricked consoles, NAND damage or lost data, especially with the experimental Peer Pressure build.
