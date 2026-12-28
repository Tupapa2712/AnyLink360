# AnyLink 360 v5.0 — more controllers, better Bluetooth, and safer installers

Hi everyone! **AnyLink 360 v5.0.0** is here.

**Use almost any controller, headset, keyboard, or mouse on your Xbox 360.** It works on **RGH / JTAG / RGH3**, **ABadAvatar + XeUnshackle**, and **Peer Pressure + pploader (experimental)**. **Bluetooth is optional.**

🔗 **Repository:** https://github.com/Tupapa2712/AnyLink360  
⬇️ **Download v5.0.0:** https://github.com/Tupapa2712/AnyLink360/releases/tag/v5.0.0

## What's new

- **New self-contained Windows installer:** no .NET install needed. It detects an old install and updates in place on the same drive and folder, keeps your settings, installs all **60 firmware files**, and removes old legacy firmware leftovers without touching `xone_dongle_02fe.bin`, `xone_dongle_02e6.bin`, or files named in `dongle.ini`.
- **No internal HDD?** The installer selects `Usb0:`, shows an explicit warning, and asks you to confirm before copying. With an internal HDD, fresh installs use `Hdd1:` by default.
- **Your plugin order is safe:** the installer reuses the existing AnyLink slot or the first free slot. It **never forces `plugin1`**, and keeps Stealth, xbdm, and other plugins. It can remove known conflicts (`UsbdSecPatch.xex`, `hiddriver.xex`, `BT360.xex`, AmpJack `xw`/`xa`) with a clear warning.
- **Works from the drive where your files live:** plugin, Manager, settings, firmware, logs, and updates use `Hdd1:`, `Usb0:`–`Usb3:`, or `IntMu:` without forcing `Hdd1:`.
- **Firmware:** 60-file pack (about 9.16 MB), downloaded with streaming by the v5.0 Manager. All chipsets prefer the new canonical files; old `bt_<vid>_<pid>_fw.bin` files are only fallbacks or explicit `dongle.ini` overrides.
- **Bluetooth and controller fixes:** more reliable startup/reconnect, TP-Link UB500 / UB500 Plus / UB600, Flydigi Vader 4 Pro/Direwolf, Razer Wolverine V2 on 17349/17511, original Xbox (Xbox Classic) games with vibration.
- **Optional USB Ethernet** (NetUsb360/CUsbEnet, kernel 17559 only, off by default, enable in the Manager).

## Quick install

1. Download **`AnyLink360_Installer.exe`** on Windows 10/11 and run it.
2. Choose your console type (RGH/JTAG/RGH3, ABadAvatar + XeUnshackle, or Peer Pressure + pploader).
3. Choose the local files included in the installer (offline) or the latest GitHub files.
4. Connect by FTP (`xbox` / `xbox`) or select the mounted Xbox drive.
5. Review the destination/conflicts and click **Install**. Restart the Xbox and open **AnyLink 360 Manager** from Aurora.

**Updating from v4.1:** use **Settings → ACTUALIZAR (GITHUB)** in the old Manager first. It updates plugin and Manager to v5.0.0 and asks for a reboot/relaunch. Then the v5.0 Manager downloads the new 60-file firmware pack (about 9.16 MB) with streaming.

**Important rules:** keep the plugin and Manager on the same drive and from the same version. Remove or disable other controller/Bluetooth/USB audio plugins. For **Peer Pressure**, do not edit `launch.ini` (use `pploader.ini` only). For **ABadAvatar + XeUnshackle**, keep `launch.ini` on `Usb0:`. Full steps and manual install are in the README.

> **Peer Pressure is experimental. Use at your own risk.** It changes protected parts of your console and hard drive; a failed install may need special hardware to recover it. The installer does not install Peer Pressure or pploader. I am not responsible for a console that will not start or for lost data.

**Tested consoles:** RGH / JTAG / RGH3 (including Corona), ABadAvatar + XeUnshackle (including Winchester), Peer Pressure + pploader (experimental, community testing), and Xbox 360 Slim with no internal HDD on `Usb0:`.

## Feedback and support

Found a problem? Open an issue: https://github.com/Tupapa2712/AnyLink360/issues  
Please include your console model, hack type, controller/adapter model, and your `AnyLink360.log` and `manager.log` if possible.

If AnyLink 360 helped you, you can support future updates on Ko-fi:

☕ **https://ko-fi.com/tupapa2712**

**Credits:** [t240.xex / 240p Dream (Tupapa2712)](https://github.com/Tupapa2712/xbox360-240p-plugin) · [AmpJack (Roasted-Codes)](https://github.com/Roasted-Codes/AmpJack) · [UsbdSecPatch (InvoxiPlayGames)](https://github.com/InvoxiPlayGames/UsbdSecPatch) · [XInputCapsPatch (dispew)](https://github.com/dispew/XInputCapsPatch) · [hiddriver360 (EinTim23)](https://github.com/EinTim23/hiddriver360) · [linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git) · [Peer Pressure (grimdoomer)](https://github.com/grimdoomer/Xbox360PeerPressure) · [pploader (proferabg)](https://github.com/proferabg/pploader) · [XboxTLS (JakobRangel)](https://github.com/JakobRangel/XboxTLS) · [BearSSL](https://www.bearssl.org/) · [Blue360 (sebastian09781)](https://github.com/sebastian09781/Blue360) · [bt360 (TommyNps)](https://github.com/TommyNps/bt360-main_clone_fix-1.0) · [NetUsb360 (marcusisdahl)](https://github.com/marcusisdahl/NetUsb360) · [CUsbEnet (proferabg)](https://github.com/proferabg/CUsbEnet)

**Thanks:** [sebastian09781 (Blue360)](https://github.com/sebastian09781/Blue360) · [TommyNps (bt360-main_clone_fix)](https://github.com/TommyNps/bt360-main_clone_fix-1.0) · and everyone on Reddit and GitHub who tested builds and shared logs.

*Tested on real Xbox 360 consoles, but every setup is different. Use at your own risk.*
