# AnyLink 360 v5.2.0 is out — Better Controllers, Safer Networking, and a Cleaner Xbox Guide

**AnyLink 360 v5.2.0** is now available for **RGH / JTAG / RGH3**, **ABadAvatar + XeUnshackle**, and **Peer Pressure + pploader (experimental)** consoles. It lets you use modern controllers, Bluetooth or USB headsets, keyboards, mice, and supported USB Ethernet adapters on your Xbox 360. Bluetooth and USB Ethernet are optional.

This release focuses on stability and compatibility: better Aurora/Nova Guide behavior, more reliable USB Ethernet/NIC handling, Bluetooth audio reconnection improvements, PowerA PS3 RF vibration, cold-boot detection for more wired controllers, and a corrected Manager version display. It also includes the major v5.1 and v5.0 features: cleaner Bluetooth audio, USB 5.1/7.1 surround sound, the Xbox Guide quick panel with a direct Manager shortcut, the on-console installation wizard, the complete Windows uninstaller, and one-click updates from older versions.

You can update from **v4.1, v5.0, or v5.1** by opening the Manager and selecting **Settings → Update**, then restarting your Xbox 360. For a fresh install, just download **`AnyLink360_Manager.xex`** and run it on the console — no PC is needed. You can also use **`AnyLink360_Installer.exe`** on Windows or follow the manual installation steps in the release notes.

**Download AnyLink 360 v5.2.0:** https://github.com/Tupapa2712/AnyLink360/releases/tag/v5.2.0

**Source, guides, and issues:** https://github.com/Tupapa2712/AnyLink360

## What's new in v5.2.0

- **Aurora/Nova Guide compatibility:** fixed the Guide hooks so the temperature and other Guide options stay visible.
- **PowerA PS3 RF vibration:** added vibration support for the PowerA 1427441-01 PS3 wireless receiver.
- **Xbox One 1537 controllers:** added the GIP v1 RSA-2048 handshake while keeping the existing v2 ECDH path intact; real-controller feedback is welcome.
- **Wired controllers at startup:** HORI, Sony, Nintendo, Steam, PowerA, PDP, Mad Catz, 8BitDo, Brook, and PS1/PS2 adapters are now detected even when they are already connected before the console starts.
- **USB Ethernet / cloud gaming:** improved NIC option handling and multi-user network attachment for supported RTL8153 adapters and cloud-gaming apps.
- **Bluetooth audio:** improved automatic reconnection when the same headset or speaker starts the connection.
- **Manager:** fixed the incorrect v5.1 badge and added a notice when the same version has a newer build.
- **Installer:** removed the old firmware-only option; normal firmware installation remains intact.

## Tested hardware

- **Console:** Xbox 360 RGH3
- **Bluetooth adapter:** TP-Link UB500 — USB ID `2357:0604`
- **USB Ethernet adapter:** Realtek RTL8153 — USB ID `0BDA:8153`

## Known issue

The **GodStix Store works**, but some users still get a red ring when starting a **cloud game**. This is still under investigation in v5.2.0. If you see it, please update to v5.2.0 and share your `AnyLink360.log` from `Apps\AnyLink 360\` in the issues tracker.

## Support

If AnyLink 360 helps you, you can support development on Ko-fi: **https://ko-fi.com/tupapa2712**

Reports are welcome on GitHub Issues: **https://github.com/Tupapa2712/AnyLink360/issues**

## Credits

Created and maintained by **Tupapa2712** and **Roasted-Codes**.

- [AmpJack](https://github.com/Roasted-Codes/AmpJack) (`Roasted-Codes`)
- [NetUsb360](https://github.com/marcusisdahl/NetUsb360) (`marcusisdahl`) and [CUsbEnet](https://github.com/proferabg/CUsbEnet) (`proferabg`)
- [UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch) (`InvoxiPlayGames`)
- [XInputCapsPatch](https://github.com/dispew/XInputCapsPatch) (`dispew`)
- [hiddriver360](https://github.com/EinTim23/hiddriver360) (`EinTim23`)
- [Blue360](https://github.com/sebastian09781/Blue360) (`sebastian09781`) and [bt360](https://github.com/TommyNps/bt360-main_clone_fix-1.0) (`TommyNps`)
- [Peer Pressure](https://github.com/grimdoomer/Xbox360PeerPressure) (`grimdoomer`) and [pploader](https://github.com/proferabg/pploader) (`proferabg`)
- [XboxTLS](https://github.com/JakobRangel/XboxTLS) (`JakobRangel`) and [BearSSL](https://www.bearssl.org/)
- [xone](https://github.com/dlundqvist/xone) (`dlundqvist`) — GIP v1 RSA reference
- [t240.xex / 240p Dream](https://github.com/Tupapa2712/xbox360-240p-plugin) (`Tupapa2712`) and linux-firmware

Thank you to everyone who tested builds, reported issues, and sent logs!
