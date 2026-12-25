# AnyLink 360 v5.0 - Compatibility and known limitations

This page lists what is confirmed, what was added in v5.0, and what is still waiting for more console tests. If something is not listed as confirmed, test it and send the log.

## Confirmed on real consoles

| Area | Status | Notes |
|---|---|---|
| RGH / JTAG / RGH3 | Supported | AnyLink 360 RGH plugin. |
| ABadAvatar + XeUnshackle | Supported | Use the XeUnshackle plugin. |
| Peer Pressure + pploader | **Experimental** | Community test plus new installer/Manager support. Peer Pressure does not officially support DashLaunch plugins. See warning below. |
| Xbox 360 Slim with **no internal HDD**, manual install on **Usb0:** | Reported working | Plugin, Manager and launch.ini on USB. CSR 4.0 dongle, Bluetooth ready, aftermarket PS4 controller working. |
| CSR 4.0 / clone Bluetooth dongles (`0A12:0001`) | Improved in v5.0 | Cold-boot recovery: if the USB reset does not re-enumerate the dongle, AnyLink closes the old node and retries. |
| TP-Link UB500 / UB500 Plus / UB600 (`2357:0604`, RTL8761BU) | Improved in v5.0 | Firmware files already included. BLE now uses Extended Scan so the RTL8761BU does not fall into the legacy-scan timeout. |
| Xbox 360 wireless receiver / wired controller | Supported | Native Xbox 360 controller path. |
| PDP Riffmaster (Xbox, `0E6F:0248`) through its USB dongle | Reported working | Peer Pressure + pploader, Xbox 360 S Trinity. Started as a GIP guitar (class `*.Xbox.Guitar.*`) and reported to titles as an Xbox 360 Guitar Hero guitar (subtype GuitarAlternate). Guitar Hero II and III: frets, strum, whammy (right stick X) and tilt Star Power (right stick Y, sent as a switch) confirmed; Rock Band menus confirmed. The pickup switch is not passed on. Other RB4 Xbox One guitars (PDP Jaguar, Mad Catz Stratocaster) use the same class and report and should work the same way, untested. |

## Added or improved in v5.0 (please confirm on your hardware)

- **8BitDo Pro 3 / Bluetooth auto-reconnect:** `config.ini` and Link Keys are now read through the Xbox NT filesystem even when the drive letter is not mounted yet. This is the fix for issue #42 and for controllers that paired correctly but did not reconnect after a reboot.
- **Flydigi Vader 4 Pro (#38):**
  - DInput / 2.4 GHz receiver: AnyLink claims the vendor HID interface 2 instead of the configuration interface and decodes the 32-byte Flydigi report, including Home/Guide.
  - Bluetooth: BLE report-map decoding plus a 15-byte Flydigi fallback and Home from byte 12.
  - Switch mode: full Switch Pro USB handshake and retry until the controller reports the 0x30 full-mode report.
- **Flydigi Direwolf 4 (#40):** same DInput/receiver path. If your Direwolf only exposes native XInput and has no vendor HID interface, switch it to DInput mode; that is the mode the controller manufacturer also recommends for Xbox 360.
- **Razer Wolverine V2 on kernel 17349 (#34):** the AmpJack GIP bridge now has a direct mode when the kernel does not have the 17559 Usbd DPC address. It also avoids the 17559-only boot rescan, so plug the controller after the dashboard has started for the first test.
- **Kernel 17511 (#42 log):** added to the supported build list together with the config-storage fix.
- **Cold-boot Bluetooth detection:** the cold probe now uses the official USBD reset/re-enumeration path first and only falls back to direct attach if reset does not produce an AddDevice. BLE is armed after HCI reset and firmware upload. This applies independently of the adapter, console model or hack; please confirm on your dongle.
- **Several BLE controllers:** BLE is on by default, advertising/scan-response data is merged so a name that arrives in a second packet is not lost, and Flydigi/Vader names are accepted for automatic connection.
- **AIC8800D80 combo Bluetooth + Wi-Fi adapter (`368B:8D81`):** USB matching now accepts the HCI interface on any interface number of a composite device. This is experimental; that combo adapter needs a different firmware/driver path and is not part of the Realtek RTL8761BU firmware family.
- **Peer Pressure + pploader (experimental):** a third plugin variant is based on the RGH build and installs to `Hdd:\PeerPressure\AnyLink360.xex`, with the loader entry in `pploader.ini` instead of `launch.ini`. This is not officially supported by Peer Pressure or pploader. Peer Pressure itself modifies NAND and HDD security sectors, and loading kernel/XAM hooks through pploader can cause instability or prevent boot. Use at your own risk; the author is not responsible for bricked consoles, NAND damage, or data loss.
- **Manager FIRMWARE screen (GitHub):** downloads a separate `firmware.txt` and `AnyLink360_firmware.pack`, verifies SHA256/size/structure, and installs the redistributable Realtek/Broadcom firmware to `Apps\AnyLink 360\firmware`. Reboot to load it. Xbox Wireless Adapter firmware (`02FE`/`02E6`) and Windows Driver Store extraction remain exclusive to the PC installer's Bluetooth Dongle Firmware Tool.
- **Windows installer file source:** choose **Latest version from GitHub** (downloads the selected plugin and Manager XEX, verifies SHA256, falls back to embedded files on failure) or **Local files included in this installer (offline)** (uses the embedded files directly, no internet needed).
- **OG Xbox / original Xbox games (XeFu, title `0xFFFE07D2`):** virtual AnyLink controllers now work in Xbox Classic games, including vibration. The kernel input hook is kept minimal/safe inside XeFu and motor strengths are normalized for any controller backend (USB, Bluetooth, BLE, AmpJack/GIP).

## Known limitations

- **Long-press RB to exit Aurora to the stock dashboard and long-press PS/Guide to power off** can be registered as a simple press when the controller is going through AnyLink. Use the original Xbox 360 controller for those two system actions for now.
- Some low-cost Bluetooth dongles still need to be unplugged and plugged in again after the console starts. v5.0 adds cold-boot recovery, but it cannot fix every clone's USB power-up behavior.
- **Flydigi in native XInput mode:** some models/dongles expose only `045E:028E` with no vendor HID interface. Those units need DInput mode on Xbox 360. The v5.0 Flydigi path uses the vendor HID interface when the controller exposes it.
- **t240.xex / 240p Dream compatibility:** the v5.0 compatibility work did not resolve this in testing. Controllers may still not be detected while 240p is active. Use an original Xbox 360 controller or run the console without the 240p add-on when using AnyLink, for now.
- The Xbox 360's native XInput stack can be too old for some newer Xbox-mode controllers. This is a console-side limitation, not something a Bluetooth firmware file can solve.
- **Peer Pressure + pploader:** Peer Pressure requires a compatible console and a mechanical HDD; pploader reads `Usb0:\pploader.ini` first and then `Hdd1:\pploader.ini`, only using `Plugin1..Plugin5` inside `[Plugins]`. The installer updates every accessible `pploader.ini`, creates an HDD fallback, writes without a UTF-8 BOM, rejects files of 16 KB or more before writing, and does not install Peer Pressure or pploader. In PC drive mode it scans other mounted drives; if the active USB file is only connected to the console or is not mountable on Windows, use FTP. A Peer Pressure update can require pploader to be reinstalled. Keep a clean `pploader.ini` USB for recovery.
- **Manager FIRMWARE screen:** requires a release with `firmware.txt` and `AnyLink360_firmware.pack`. The download is the complete redistributable pack of **60 files (about 9.16 MB)** and is installed with streaming; it does not include Xbox Wireless Adapter firmware or Driver Store files. Reboot after installing. Old legacy leftovers (`rtl8192ee/eu`, extracted `bt_*`) are cleaned, while `xone_dongle_02fe.bin`, `xone_dongle_02e6.bin`, and files named by `firmware=`/`config=` in `dongle.ini` are never deleted.

## Why the firmware tool is not a 100% compatibility guarantee

The installer and Manager already include a Bluetooth firmware loader for supported Realtek/Broadcom chipsets; the Manager's FIRMWARE screen can also download the redistributable base pack from GitHub. It does **not** make every dongle or controller compatible, because:

1. **Firmware only applies to supported radios.** A chipset or firmware revision that is not in the database has nothing to upload.
2. **It cannot add a controller protocol.** Flydigi, Direwolf, Switch, PS4 and Xbox controllers need HID/GIP/BLE protocol handling in the plugin; their radio firmware is not what makes the buttons work.
3. **AIC8800D80 and other combo adapters** use a different Bluetooth/Wi-Fi architecture and are not covered by the RTL8761BU files.
4. **2.4 GHz dongles do not use Bluetooth firmware.** They need a USB HID profile and pairing mode support.
5. **CSR 4.0 clones use ROM firmware** and cannot be reflashed by the tool; they need correct cold-boot timing and recovery.
6. **The controller must be in the right mode** (DInput / XInput / Switch / 2.4 GHz / BLE) and in pairing mode.
7. **USB enumeration and storage timing matter.** The installer copies files, but if the console has no HDD or the drive letter is not mounted at boot, the plugin must use the NT path; v5.0 now does this for `config.ini`.
8. **Other plugins can still conflict.** Remove or disable other controller/Bluetooth/USB-audio plugins and put AnyLink first in `launch.ini` for the cleanest test.

No installer can guarantee 100% compatibility with every controller and every dongle. v5.0 fixes the reported models and adds diagnostics, but each new proprietary device must be checked on a real console.

## Installer and Manager version match

- AnyLink 360 v5.0 uses IPC protocol **5.0**; the v5.0 plugin and v5.0 Manager must be updated together. A mixed installation does not produce the false `PLUGIN ON DISK - REBOOT CONSOLE` message.
- The Windows installer is self-contained (no .NET install needed), detects an existing install and updates in place on the same unit/location while preserving settings. Fresh installs default to `Hdd1:` when an internal HDD is detected. With no HDD, `Usb0:` is selected only after an explicit warning and user confirmation. It reuses the AnyLink slot or the first free slot and never forces `plugin1`.
- The Windows installer tries the **latest GitHub Release** for the selected plugin and Manager XEX, verifies SHA256, and falls back to its **embedded payload** (which includes all 60 firmware files). It does not depend on loose files next to the `.exe`; running it from a project folder with an old `Apps\AnyLink 360 Manager\default.xex` can no longer install the old Manager with the new plugin.
- For a manual install, use the plugin and Manager from the same release to get all current fixes.

## Reporting a problem

Open an issue with:

- The controller/dongle exact model and USB ID (`VID:PID`) if known.
- Console model, exploit (RGH/JTAG/RGH3, ABadAvatar/XeUnshackle, Peer Pressure/pploader).
- Kernel build and whether the console has an internal HDD.
- `Hdd1:\Apps\AnyLink 360\AnyLink360.log` or `Usb0:\Apps\AnyLink 360\AnyLink360.log`.
- `manager.log` if the problem is in the Manager.
- For t240/240p Dream: t240 version and whether `hidmouse.xex` is loaded.
- For Peer Pressure/pploader: whether the plugin is listed in the active `pploader.ini`, which drive holds that file, and whether `Hdd:\PeerPressure\pploader.xex` exists.
- For FIRMWARE: the `[FIRMWARE]` lines from `manager.log`, the target `Apps\AnyLink 360\firmware` path, and the adapter model/VID:PID.
