# AnyLink 360 — version 2.0

**Use almost any controller and headphones on your Xbox 360 — wired or Bluetooth.**

AnyLink 360 lets you connect PlayStation, Xbox, Switch and generic controllers, plus Bluetooth or USB headphones, on an RGH/JTAG console or on ABadAvatar + XeUnshackle. It works in the dashboard, in Aurora and in games.

It has two parts:

- **AnyLink360.xex** — the plugin. It loads with the console and makes controllers and headphones appear as normal Xbox 360 devices.
- **AnyLink 360 Manager** — the app. Open it from Aurora to see what is connected, pair devices, change volume and remap buttons with a guided wizard.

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

## How to install (super simple)

1. **Download the right plugin:**
   - RGH/JTAG → `AnyLink360_RGH.xex`
   - ABadAvatar + XeUnshackle → `AnyLink360_XeUnshackle.xex`
   - Also download `AnyLink360_Manager_v2.0.zip`.

2. **Copy to the root of the console's internal HDD** (`Hdd1:`):
   - the `Apps` folder,
   - the `Aurora` folder,
   - the plugin, **renamed to `AnyLink360.xex`**.

   **Never install the plugin or the Manager on a USB drive** (especially not the USB drive used to boot ABadAvatar / XeUnshackle).

3. **Enable it in DashLaunch:** open DashLaunch → Plugins → add `AnyLink360.xex` in a free slot → save → **reboot**.

4. **Open "AnyLink 360 Manager" from Aurora.** If the top bar is green, it's working. Press **Scan** and connect your controller.

> Don't know what "root" means? It is the first level of the internal HDD: put the folders next to `Content`, not inside another folder.

---

## Bugs fixed

- **No more E71, red light or boot freezes.**
- **No more freezing when plugging in a wired controller.**
- **DualShock 3 over Bluetooth now works** (before, only the LEDs blinked).
- **DualShock 4 over Bluetooth connects correctly.**
- **Analog sticks work again in Aurora.**
- **Player 1 is no longer stolen** when another controller connects.
- **The selected language is saved** and no longer resets to English.
- **The plugin is detected from any folder on the internal HDD**, and from any DashLaunch slot.
- **The Home button no longer opens the Guide during remapping.**
- **The Manager reports failed saves** instead of always showing "Saved".

## New features

- **XInputCapsPatch built in** — controllers are recognized as real gamepads.
- **Guided remapping** step by step + **factory reset**.
- **Switch controller support.**
- **Bluetooth audio toggle** in `config.ini` (`bt_audio_enabled`).
- **Works from any DashLaunch plugin slot.**

---

## Compatibility (tested)

| Console | Status |
|---|---|
| Xbox 360 Slim (Corona) + RGH | ✅ Tested |
| Xbox 360 E (Winchester) + ABadAvatar + XeUnshackle | ✅ Tested |

**Controllers:** PS3, PS4, PS5, Xbox One/Series, Switch, GameSir, 8BitDo and generic.
**Audio:** Bluetooth and USB on both console types.

---

## Notes

- Remapping on Switch and some GameSir controllers may have small details still under review.
- If Bluetooth audio freezes your ABadAvatar/XeUnshackle console, set `bt_audio_enabled=0` in `Apps\AnyLink 360\config.ini` and use USB or TV audio.
- The plugin creates `Apps\AnyLink 360\` on first run (with `config.ini` and `AnyLink360.log`).

## Known Issues

- **Bluetooth dongle is not detected at cold boot on ABadAvatar/XeUnshackle (not fixed yet).** If the dongle is already plugged in when the console starts, it will not be found. **You always have to unplug the dongle and plug it back in with the console already turned on.**
- **Do not install the plugin or the Manager on the USB drive used to boot ABadAvatar/XeUnshackle (not fixed yet).** The console crashes. Both files must be installed on the internal HDD (`Hdd1:`).

---

## Credits

- [UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch) — built into AnyLink 360.
- [XInputCapsPatch](https://github.com/dispew/XInputCapsPatch) — built into AnyLink 360.
- [hiddriver360](https://github.com/EinTim23/hiddriver360) — a version of it is built into AnyLink 360.

## Special thanks

- [sebastian09781 — Blue360](https://github.com/sebastian09781/Blue360): for the shared BT360 lineage and his work for the community. No code from Blue360 is used in AnyLink 360.
- [TommyNps — bt360-main_clone_fix](https://github.com/TommyNps/bt360-main_clone_fix-1.0): his bt360 work helped a lot with the research behind this project. No code from that repository is used in AnyLink 360.
