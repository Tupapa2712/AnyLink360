# AnyLink 360
<img width="2720" height="1530" alt="Anylink" src="https://github.com/user-attachments/assets/0f303d99-6baa-4a81-a53d-0f3ac74b238a" />

**Use almost any controller and headphones on your Xbox 360 — wired or Bluetooth.**

AnyLink 360 lets you plug in or pair PlayStation, Xbox, Switch and generic controllers, and use Bluetooth or USB headphones, on a modded Xbox 360. No game patches, no per-game setup: it works in the dashboard, in Aurora, and in your games.

Works on **RGH / JTAG** consoles and on **ABadAvatar + XeUnshackle**.

---

## What it is

AnyLink 360 has two parts:

| Part | What it is | What it does |
|---|---|---|
| **AnyLink360.xex** (the plugin) | A small file that loads with your console at startup | Detects controllers and headphones and makes the console see them as normal Xbox 360 devices. |
| **AnyLink 360 Manager** (the app) | An app you open from Aurora | Shows what is connected, pairs new devices, changes volume, and lets you remap buttons with a guided wizard. |

In short: **the plugin does the work in the background, and the Manager is the menu where you control it.**

### What you can do with it

- 🎮 **Controllers** — PS3, PS4, PS5, Xbox One/Series, Switch, GameSir, 8BitDo and generic pads, wired or Bluetooth, up to **4 at the same time**.
- 🎧 **Audio** — Bluetooth headphones/speakers and USB audio, in the dashboard and in games.
- 🔄 **Auto-reconnect** — paired devices connect again by themselves.
- 📳 **Vibration** — supported on compatible controllers.
- 🎛️ **Guided remapping** — change any button step by step, or reset everything to factory defaults.
- 🔔 **On-screen notices** — a small popup tells you when a device connects or disconnects.

---

> **⚠️ IMPORTANT — CLEAN INSTALL REQUIRED**
>
> **Before installing v2.0, completely delete all files from your previous installation: the old plugin AND the old Manager with all of its folders. Do not copy the new files over the old ones — install v2.0 from scratch.**

> **⚠️ INTERNAL HDD REQUIRED**
>
> **The plugin and the Manager must be installed on the console's internal hard drive (`Hdd1:`). Do NOT put them on the USB drive that ABadAvatar / XeUnshackle boots from: the console will crash. There is no other supported location.**

> **⚠️ DO NOT COMBINE WITH UsbdSecPatch OR hiddriver360**
>
> **AnyLink 360 already includes UsbdSecPatch and a version of hiddriver360 built in. Do not load `UsbdSecPatch.xex` or `hiddriver.xex` as separate plugins in DashLaunch at the same time: they conflict with AnyLink 360 and cause errors and malfunction. Use only `AnyLink360.xex`.**

## How to install (step by step, no jargon)

You do **not** need to know anything about plugins. Just follow these 4 steps.

### 1. Download the right file for your console

| Your console | File to download |
|---|---|
| RGH / JTAG | `AnyLink360_RGH.xex` |
| ABadAvatar + XeUnshackle | `AnyLink360_XeUnshackle.xex` |

Also download `AnyLink360_Manager_v2.0.zip` (it contains the Manager app and the Aurora cover art).

> Not sure which one you have? If your console boots with Aurora and you use ABadAvatar or XeUnshackle, take the `XeUnshackle` file. Otherwise take the `RGH` one.

### 2. Copy the files to the internal hard drive

Connect your Xbox 360 **internal hard drive** to your PC —or use FTP— and copy to the **root** of `Hdd1:`:

1. The `Apps` folder (this is the Manager app).
2. The `Aurora` folder (this puts a nice cover in Aurora).
3. The plugin file, **renamed to `AnyLink360.xex`**.

> "Root" means the first level of the drive, next to folders like `Content` or `Apps`, not inside another folder.

> **Do not install the plugin or the Manager on a USB drive. In particular, never use the USB drive that ABadAvatar / XeUnshackle boots from: the console crashes.**

### 3. Turn it on in DashLaunch

1. On your console, open **DashLaunch**.
2. Go to **Plugins** and add `AnyLink360.xex` in a free slot.
3. Save and **reboot the console**.

> If you prefer, edit `launch.ini` and add a line like `plugin1 = Hdd:\AnyLink360.xex` (keep it on the internal HDD, in the same folder where you copied the file).

### 4. Open the Manager and you're done

Open **AnyLink 360 Manager** from Aurora. If the bar at the top is **green**, the plugin is running.

Now press **Scan** (or just turn on your controller) and enjoy.

---

## What's new in version 2.0

### 🐛 Bugs fixed

- **No more E71 error, red light or boot freezes.** The plugin no longer touches a fixed memory address that broke some consoles.
- **No more freezing when plugging in a wired controller.** USB work was moved out of a critical moment at startup.
- **DualShock 3 over Bluetooth now works.** Before, the LEDs only blinked; now the controller actually connects and sends input.
- **DualShock 4 over Bluetooth connects properly** (lightbar included).
- **Analog sticks respond again in Aurora.**
- **Player 1 is no longer "stolen"** when you connect another controller.
- **The language you choose is now saved** and no longer resets to English.
- **The plugin is found from any folder on the internal HDD**, and from any DashLaunch slot.
- **The Home button no longer opens the Xbox Guide while remapping**, so you can capture it like any other button.
- **The Manager now tells you when saving fails** instead of always saying "Saved".

### ✨ New features

- **XInputCapsPatch built in** — controllers are reported as real gamepads, so games and Aurora accept them correctly.
- **Guided remapping** — a step-by-step wizard plus **factory reset** to go back to the original layout.
- **Switch controller support.**
- **Bluetooth audio can be turned on or off** from `config.ini` (`bt_audio_enabled`).
- **Works from any DashLaunch slot** — it does not matter which plugin slot you use.

---

## Compatibility (tested on)

| Console | Status |
|---|---|
| Xbox 360 Slim (Corona) + RGH | ✅ Tested |
| Xbox 360 E (Winchester) + ABadAvatar + XeUnshackle | ✅ Tested |

**Controllers:** PS3, PS4, PS5, Xbox One/Series, Switch, GameSir, 8BitDo and generic.
**Audio:** Bluetooth and USB on both console types.

> Tested with the two consoles above. Other RGH/JTAG models should work too, but they have not been tested by us.

---

## Notes

- Remapping on **Switch** and some **GameSir** controllers may still have small details under review.
- The plugin creates `Apps\AnyLink 360\` on your internal HDD the first time it runs. There you will find `config.ini` and `AnyLink360.log` (useful if you need to report a problem).

## Known Issues

- **Bluetooth dongle is not detected at cold boot on ABadAvatar/XeUnshackle (not fixed yet).** If the dongle is already plugged in when the console starts, it will not be found. **You always have to unplug the dongle and plug it back in with the console already turned on.**
- **Do not install the plugin or the Manager on the USB drive used to boot ABadAvatar/XeUnshackle (not fixed yet).** The console crashes. Both files must be installed on the internal HDD (`Hdd1:`).

---

## Credits

- [UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch)
- [XInputCapsPatch](https://github.com/dispew/XInputCapsPatch)
- [hiddriver360](https://github.com/EinTim23/hiddriver360)

## Special thanks

- [sebastian09781 — Blue360](https://github.com/sebastian09781/Blue360): for the shared BT360 lineage and his work for the community.
- [TommyNps — bt360-main_clone_fix](https://github.com/TommyNps/bt360-main_clone_fix-1.0): his bt360 work helped a lot with the research behind this project..

Thanks to the Xbox 360 homebrew community for the tools, documentation and testing.
