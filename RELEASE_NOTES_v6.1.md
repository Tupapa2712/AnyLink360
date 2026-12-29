# AnyLink 360 v6.1.0

**New: turn the console's plugins on and off from the Manager, and Simplified Chinese.** Tested so far on one console, an RGH. Keep a copy of your files before updating. [6.0.0](https://github.com/Tupapa2712/AnyLink360/releases/tag/v6.0.0) is still available.

## New since 6.0.0

**Turn plugins on and off from the Manager**
- **Settings → CONSOLE PLUGINS** shows the plugins in each slot of `launch.ini` (DashLaunch) or `pploader.ini` (Peer Pressure). Press **A** to turn any of them off or on again, not only AnyLink. No PC and no DashLaunch needed.
- It asks before it changes anything, keeps a copy of the file (`.anylink.bak`) and does not delete the plugin's line.
- The change applies when you restart the console. Press **X** to restart from that screen.
- If you turn AnyLink off, the Manager still opens and you can turn it on again there. Keep an Xbox 360 controller at hand: the others will not work until then.
- A `launch.ini` in the console's flash memory is shown, but it cannot be changed from there.

**Simplified Chinese (简体中文)**
- In the Manager, the Guide panel and the plugin messages: **Settings → LANGUAGE → 简体中文**. That makes 8 languages.
- Console pop-ups use the console's own font, so they appear in Traditional Chinese unless the console is set to Simplified Chinese.
- The on-screen keyboard types Latin letters only, and the Windows installer is not in Chinese.

**Fixed**
- Long texts in the update, install and firmware screens had their lines too close together, in every language.

Everything else works as in 6.0.0: see the [6.0 notes](https://github.com/Tupapa2712/AnyLink360/blob/main/RELEASE_NOTES_v6.0.md), with its known problems and its cloud gaming notice.

## Update

First copy to your PC: `launch.ini` (or `pploader.ini`), `AnyLink360.xex` and the `Apps\AnyLink 360` folder. If Cloud Gaming Mode is on, turn it off and restart.

- **From 6.0:** open the Manager, go to **Settings → UPDATE (GITHUB) → UPDATE EVERYTHING** and restart. Or run `AnyLink360_Installer.exe` 6.1.
- **From 5.3 or earlier:** follow [these steps](README.md#update-from-53-or-earlier).
- **New install:** [instructions](README.md#install). Without internet, use `AnyLink360_Manager_v6.1.zip`.

**If something goes wrong:** use **Go back to the previous version**, in the installer or in the Manager's update screen. If the console does not start well, hold **LB + RB** while it starts, or remove the AnyLink line from `launch.ini` on your PC.

## Not tested yet

The new plugin screen on JTAG, ABadAvatar + XeUnshackle and Peer Pressure. [Tell us](https://github.com/Tupapa2712/AnyLink360/issues) how it goes, with your console type and `manager.log`.

## Support and credits

☕ **https://ko-fi.com/tupapa2712**

Chinese fonts: [Noto Sans SC](https://github.com/google/fonts/tree/main/ofl/notosanssc) (SIL Open Font License) and [Boutique Bitmap 9x9](https://github.com/scott0107000/BoutiqueBitmap9x9) (its own license). Everyone else is in [CREDITS.md](CREDITS.md) and [docs/THIRD_PARTY_NOTICES.txt](docs/THIRD_PARTY_NOTICES.txt).
