# AnyLink 360 v6.2 - Compatibility and known limitations

**Version 6.2 has been tested on one console so far** (JTAG with Aurora, RTL8153 network adapter, AIC8800D80 Wi-Fi adapter and TP-Link UB500). The short tables are in the [README](README.md#compatibility). This page has the details.

| Status | What it means |
|---|---|
| Works | AnyLink 360 supports it. If yours gives you trouble, [open an issue](https://github.com/Tupapa2712/AnyLink360/issues). |
| Experimental | It works, but it is still subject to trial and error. |
| Needs a setting | It needs an option that is off by default. |

This page is updated with what people report. Models with open reports are in [Known reports](#known-reports).

## Consoles

| Setup | Plugin file | Status | Note |
|---|---|---|---|
| RGH / JTAG / RGH3, kernel 17559 | `AnyLink360_RGH.xex` | Works | |
| ABadAvatar + XeUnshackle | `AnyLink360_XeUnshackle.xex` | Works | |
| Console without a hard drive (`Usb0:`) | the one for your console | Works | One user report. |
| Peer Pressure + pploader | `AnyLink360_PeerPressure.xex` | Experimental | See [Known reports](#known-reports). |
| Kernels 17349 and 17511 | the one for your console | Works | |
| Cloud gaming (GodStix / NexusPlay) | the one for your console | Works | Detected by itself since 6.2. Tested with GodStix; NexusPlay not tested yet with 6.2. |

## Other plugins

The Manager and the PC installer list the plugins they know. Nothing is removed from `launch.ini` or `pploader.ini` unless you tick it, and a `.bak` copy is kept.

To turn any plugin off without deleting it, use **Settings → CONSOLE PLUGINS** in the Manager. It works with the `launch.ini` and `pploader.ini` files on the hard drive and USB drives, and applies when you restart. A `launch.ini` in flash memory is shown but cannot be changed.

| Plugin | With AnyLink 360 |
|---|---|
| Blue360 / BT360, hiddriver360 and other USB controller drivers, X360Remap, NetUsb360 / CUsbEnet, standalone AmpJack (`xw.xex`, `xw1.xex`, `xa.xex`), USB audio drivers | Remove them: they use the same devices |
| UsbdSecPatch, XInputCapsPatch | Not needed: already built in (XeUnshackle brings its own UsbdSecPatch) |
| WirelessInput360, Omni 360 Input Bridge | May show controllers twice |
| GodStixTools | Uses the same memory area; we do not know whether both load together |
| Omni 360 Guide, guia360, NexusPlugin, hidmouse | AnyLink steps aside when it cannot share |
| NexusLink, GsNetIso, stores and dashboards | Not touched |

## Controllers and accessories

| Device | Status | Note |
|---|---|---|
| Xbox 360 wired pad and wireless receiver | Works | Handled by the console. |
| Xbox One / Series X\|S | Works | Cable and Bluetooth. |
| Xbox Wireless Adapter for Windows | Works | Needs a file from Microsoft (the PC installer can download it). |
| Original Xbox pads (Duke, Controller S), with an adapter | Works | |
| PlayStation 1 / PlayStation 2 pads, with a USB adapter | Works | |
| PlayStation 3 (DualShock 3, Sixaxis) | Works | Plug in by cable once to pair by Bluetooth. |
| HORI Pad 3 Turbo | Works | |
| PlayStation 4 (DualShock 4) | Works | Cable and Bluetooth. |
| PlayStation 5 (DualSense, DualSense Edge) | Works | Cable and Bluetooth. |
| Switch Pro (Nintendo and third-party), Joy-Con | Works | Cable and Bluetooth. |
| Wii Remote, alone or with Nunchuk, Classic Controller or Classic Controller Pro | Works | No pointer, no MotionPlus. Shaking and tilting can act as a button or stick (off by default). See [docs/MANDOS_WII_GC.md](docs/MANDOS_WII_GC.md) (Spanish). |
| Wii U Pro Controller | Works | |
| GameCube, with the Wii U / Switch adapter (`057E:0337`) | Works | Up to four players. WaveBird has no vibration. |
| Other GameCube adapters in PC mode | Works | Seen as a generic pad. Use the "Wii U" switch if there is one. |
| raphnet Wii adapters | Works | |
| Google Stadia, by Bluetooth | Needs confirmation | Fixed in 6.2. The Capture and Assistant buttons do nothing. |
| 8BitDo | Works | Cable, 2.4 GHz and Bluetooth, depending on the model. |
| GameSir | Works | Cable, 2.4 GHz and Bluetooth, depending on the model. |
| Flydigi, EasySMX, Razer, GuliKit, iPega and other brands | Works | Depends on the model and its mode. The iPega PG-9218 takes 10 to 15 seconds after start. |
| PowerA PS3 wireless receiver (`20D6:576D`) | Works | Vibration is new in 6.0. |
| Arcade sticks | Works | |
| Unknown pads | Works | 6.0 has automatic mapping for 381 more models, and a "press each button" assistant. If buttons change for the worse, turn off the known controller list in the Manager. |
| ShanWan Twin (`2563:0555`) | Needs a setting | Set `usbd_cfglen_patch=1` in `config.ini` and restart. If anything gets worse, set it back to 0. |
| Rock Band 4 guitars for Xbox One (PDP Riffmaster, PDP Jaguar, Mad Catz Stratocaster) | Experimental | New in 6.0, from [PR #69](https://github.com/Tupapa2712/AnyLink360/pull/69). |
| PS3 and Wii guitars and drums (USB), wheels, pedals | Experimental | Calibrate wheels in the Manager. No force feedback. No Guitar Hero Live. |
| Keyboard and mouse | Works | |
| Direct aim with the mouse | Experimental | Offline, listed games only. Off by default. |
| Bluetooth headsets and speakers | Works | |
| USB headsets and sound cards (stereo, 5.1, 7.1) | Works | |
| USB network adapters | Works | List below. |
| Android phone as internet (USB cable) | Experimental | Off by default. |

## Known reports

These models have an open report. Versions 6.0 and 6.2 have changes for many of them, and we are waiting for their owners to confirm. If you have one, tell us how it goes.

| Device | What was reported | Issue |
|---|---|---|
| Some Xbox Series pads | Froze the console by cable; not found by Bluetooth | [#37](https://github.com/Tupapa2712/AnyLink360/issues/37) |
| DualShock 4 and DualSense | Holding the PS button, and the XBGuard menu. Not solved in 6.2 | [#35](https://github.com/Tupapa2712/AnyLink360/issues/35) |
| DualSense / DualSense Edge by cable | Disconnects on its own | [#44](https://github.com/Tupapa2712/AnyLink360/issues/44) |
| Flydigi Vader 4 Pro, Direwolf 4, Dunefox | Connected, but no buttons in Xbox 360 mode | [#38](https://github.com/Tupapa2712/AnyLink360/issues/38), [#40](https://github.com/Tupapa2712/AnyLink360/issues/40), [#71](https://github.com/Tupapa2712/AnyLink360/issues/71) |
| Razer Wolverine V2 | Not found, or stops when a game starts | [#34](https://github.com/Tupapa2712/AnyLink360/issues/34), [#51](https://github.com/Tupapa2712/AnyLink360/issues/51) |
| Fantech Revolver II | Buttons mixed up | [#32](https://github.com/Tupapa2712/AnyLink360/issues/32), [#45](https://github.com/Tupapa2712/AnyLink360/issues/45) |
| GameSir G7 HE | Disconnects in original Xbox games | [#70](https://github.com/Tupapa2712/AnyLink360/issues/70) |
| EasySMX D10 | Buttons pressed on their own | [#65](https://github.com/Tupapa2712/AnyLink360/issues/65) |
| NexiGo NS32 (`057E:2009`) | Connected and disconnected in a loop. Fixed in 6.2, waiting for confirmation | [#55](https://github.com/Tupapa2712/AnyLink360/issues/55) |
| Orbita OT-PCG19 (`20BC:5500`), ShanWan Twin (`2563:0555`), Data Frog Y3A (`0810:0001`) | Receiver not found | [#61](https://github.com/Tupapa2712/AnyLink360/issues/61), [#53](https://github.com/Tupapa2712/AnyLink360/issues/53), [#79](https://github.com/Tupapa2712/AnyLink360/issues/79) |
| Genius TwinWheel | Not detected | [#74](https://github.com/Tupapa2712/AnyLink360/issues/74) |
| Google Stadia controller by Bluetooth | No input. Fixed in 6.2, waiting for confirmation | [#76](https://github.com/Tupapa2712/AnyLink360/issues/76) |
| Sony Platinum PS4 headset | Noise and low volume | [#78](https://github.com/Tupapa2712/AnyLink360/issues/78) |
| RTL8153 behind a USB hub | Freezes the console | [#59](https://github.com/Tupapa2712/AnyLink360/issues/59) |
| TP-Link UB600 plugged in before power on | Not found | [#73](https://github.com/Tupapa2712/AnyLink360/issues/73) |
| Peer Pressure | The plugin does not load | [#64](https://github.com/Tupapa2712/AnyLink360/issues/64) |

## Bluetooth adapters

**TP-Link UB500**, **TP-Link UB5A** and **Realtek `2550:8761`** have been confirmed by users. Any adapter with the standard Bluetooth interface is tried. Some **CSR 4.0 clones** need to be plugged in again after starting.

| Chip | USB IDs |
|---|---|
| CSR 4.0 and clones | `0A12:0001` |
| Realtek (firmware from the package) | `0BDA:8771`, `0BDA:A725`, `2357:0604`, `2357:0605`, `37AD:0600`, `2C4E:0115`, `2B89:6275`, `0B05:190E`, `0BDA:8761`, `2550:8761`, `0BDA:B851`, `0BDA:8760`, `0BDA:8723`, `0BDA:B001`, `0BDA:A729`, `0BDA:C822`, `0BDA:2852`, `0BDA:C852`, `0BDA:4852`, `0BDA:B00C` |
| Broadcom | `0A5C:21E8`, `0A5C:21E6`, `0A5C:21D7` |
| Intel | `8087:0A2B`, `8087:0026`, `8087:0AAA` |
| MediaTek MT7615, MT7663, MT7668, MT7921, MT7922 (firmware from the package) | `0E8D:0608`, `13D3:3560`, `043E:310C`, `04CA:3801`, `043E:3109`, `0489:E0C8`, `0489:E0CD`, `0489:E0D8`, `0489:E0D9`, `0489:E0E0`, `0489:E0E2`, `0489:E0E4`, `0489:E0F1`, `0489:E0F2`, `0489:E0F5`, `0489:E0F6`, `0489:E102`, `04CA:3802`, `04CA:3804`, `13D3:3563`, `13D3:3564`, `13D3:3567`, `13D3:3568`, `13D3:3578`, `13D3:3583`, `35F5:7922`, `0E8D:7961`, and other MediaTek brand IDs from Linux btusb |
| Barrot (no firmware needed) | `33FA:0001`, `33FA:0010` |
| Actions ATS2851 | `10D7:B012` |
| AICSemi AIC8800D80 | see [Wi-Fi and Bluetooth on the same adapter](#wi-fi-and-bluetooth-on-the-same-adapter) |
| **UGREEN Bluetooth 6.0** (Barrot) `33FA:0012` | We need a log from someone who has one. |

The UGREEN BT701 (`0A12:4007`) is a USB sound card with its own Bluetooth inside, not a Bluetooth adapter.

## USB network adapters

Turn them on in the Manager (USB Ethernet). Only these are used:

| Chip | USB IDs | Status |
|---|---|---|
| Realtek RTL8153 / RTL8153B | `0BDA:8153`, `2357:0601`, `2357:0602`, `04E8:A101`, `13B1:0041`, `0955:09FF`, `2001:B301`, `413C:B097`, `0B05:1976`, `20F4:E02B`, `20F4:E02C`, `17EF:304F`, `17EF:3054`, `17EF:3062`, `17EF:3069`, `17EF:3082`, `17EF:3098`, `17EF:7205`, `17EF:720C`, `17EF:7214`, `17EF:721E`, `17EF:A359`, `17EF:A387` | Works |
| ASIX AX88179, AX88179A/B, AX88772D, AX88279 | `0B95:1790`, `04B4:3610`, `2001:4A00`, `0DF6:0072`, `04E8:A100`, `17EF:304B`, `050D:0128`, `0930:0A13`, `0711:0179`, `07C9:000E`, `07C9:000F`, `07C9:0010` | Works |
| ASIX AX88178A | `0B95:178A` | Works |
| ASIX AX88178 | `0B95:1780`, `08DD:0114`, `0411:006E`, `0DF6:0056`, `0DF6:061C`, `0789:0160`, `1737:0039`, `04BB:0930`, `050D:5055`, `14EA:AB11` | Works |

## Wi-Fi (experimental)

**The AIC8800D80 is confirmed on our console**: on 5 GHz it reached 96 Mbps with 6.2 (about 5 Mbps with 6.0). Users have also connected with RTL8812BU and RTL8821AU adapters. We have not tested the other chips. Wi-Fi is off by default. Turn it on in the Manager, in **WI-FI**.

| Chip | Band | USB IDs |
|---|---|---|
| Realtek RTL8811CU / RTL8821CU | 2.4 + 5 GHz | `0BDA:2006`, `0BDA:8731`, `0BDA:8811`, `0BDA:B820`, `0BDA:B82B`, `0BDA:C80C`, `0BDA:C811`, `0BDA:C820`, `0BDA:C821`, `0BDA:C82A`, `0BDA:C82B`, `2001:331D`, `2C4E:0105`, `7392:C811`, `7392:D811` |
| Realtek RTL8812BU / RTL8822BU | 2.4 + 5 GHz | `0BDA:B812`, `0BDA:B82C`, `0BDA:2102`, `7392:B822`, `7392:C822`, `7392:D822`, `7392:E822`, `7392:F822`, `0BDA:B81A`, `0B05:1841`, `0B05:184C`, `0B05:19AA`, `0B05:1870`, `0B05:1874`, `2001:331E`, `2001:331C`, `2001:331F`, `13B1:0043`, `13B1:0045`, `2357:012D`, `2357:0138`, `2357:0115`, `2357:012E`, `2357:0116`, `2357:0117`, `0846:9055`, `0E66:0025`, `04CA:8602`, `20F4:808A`, `20F4:805A`, `056E:4011`, `2C4E:0107`, `2C4E:010A`, `2001:3322`, `0411:03D1`, `0411:03D0` |
| Realtek RTL8822CU | 2.4 + 5 GHz | `0BDA:C82C`, `0BDA:C812`, `0BDA:C82E`, `0BDA:D820`, `0BDA:D82B`, `2001:3329` (`13B1:0043` is listed under 8822B) |
| Realtek RTL8812AU | 2.4 + 5 GHz | `0BDA:8812`, `0BDA:881A`, `0BDA:881B`, `0BDA:881C`, `0409:0408`, `0411:025D`, `04BB:0952`, `050D:1106`, `050D:1109`, `0586:3426`, `0789:016E`, `07B8:8812`, `0846:9051`, `0B05:17D2`, `0DF6:0074`, `0E66:0022`, `1058:0632`, `13B1:003F`, `148F:9097`, `1740:0100`, `2001:330E`, `2001:3313`, `2001:3315`, `2001:3316`, `2019:AB30`, `20F4:805B`, `2357:0101`, `2357:0103`, `2357:010D`, `2357:010E`, `2357:010F`, `2357:0122`, `2604:0012`, `7392:A822` |
| Realtek RTL8811AU / RTL8821AU | 2.4 + 5 GHz | `0BDA:0811`, `0BDA:0820`, `0BDA:0821`, `0BDA:8822`, `0BDA:0823`, `0BDA:A811`, `0411:0242`, `0411:029B`, `04BB:0953`, `056E:4007`, `056E:400E`, `056E:400F`, `0846:9052`, `0E66:0023`, `2001:3314`, `2001:3318`, `2019:AB32`, `20F4:804B`, `2357:011E`, `2357:011F`, `2357:0120`, `3823:6249`, `7392:A811`, `7392:A812`, `7392:A813`, `7392:B611` |
| MediaTek MT7921AU | 2.4 + 5 GHz | `0E8D:7961`, `3574:6211`, `0846:9060`, `0846:9065`, `35BC:0107` |
| MediaTek MT7612U / MT7632U | 2.4 + 5 GHz | `0E8D:2870`, `0B05:1833`, `0B05:17EB`, `0B05:180B`, `0E8D:7612`, `057C:8503`, `7392:B711`, `056E:400A`, `0E8D:7632`, `0471:2126`, `0471:7600`, `2C4E:0103`, `0846:9014`, `0846:9053`, `2357:0137` |
| AICSemi AIC8800D80 | 2.4 + 5 GHz | `A69C:8D80` (before its firmware), `A69C:8D81`, `A69C:8D83`, `368B:8D81` |

- Some adapters first show up as a CD drive. AnyLink ejects it by itself.
- **Not supported:** other AIC8800 chips, MT7902, Intel and Broadcom Wi-Fi, and anything not listed.

### Wi-Fi and Bluetooth on the same adapter

| Adapter | Wi-Fi driver | Bluetooth driver | Both at once | What it needs |
|---|:---:|:---:|:---:|---|
| AIC8800D80 with Bluetooth (boots as `A69C:8D80`, runs as `A69C:8D81` or `368B:8D81`) | yes | yes | **works** (6.0, RGH) | Firmware from the package (below). Bluetooth works with `wifi=0`; Wi-Fi needs `wifi=1`. No WPA3. |
| Realtek RTL8821CU, RTL8822BU, RTL8822CU or RTL8821AU **with** Bluetooth | yes | yes | should work | Firmware from the package. Bluetooth works with `wifi=0`; Wi-Fi needs `wifi=1`. |
| MediaTek MT7921AU | yes | yes, if the adapter exposes a Bluetooth interface | should work | Firmware from the package, chosen by reading the chip. Bluetooth works with `wifi=0`; Wi-Fi needs `wifi=1`. |
| MediaTek MT7632U | yes (as MT76x2) | **no** (no public source for its Bluetooth loading) | no | Expect Wi-Fi only. |

Only the AIC8800D80 has been tried on a console. Many adapters with these chips are sold without Bluetooth. Table by USB ID (Spanish): [docs/ADAPTADORES_DOBLES.md](docs/ADAPTADORES_DOBLES.md).

### Networks and limits

- Home networks: open, WPA2 and WPA3. **Not** WEP, WPA, TKIP or company networks.
- WPA3 does not work with AIC8800, and some older WPA3 routers need WPA2 allowed.
- Much slower than the number on the box. A cable is better for online play.
- One Wi-Fi adapter at a time. A USB network cable adapter goes first. Do not put both in the same pair of USB ports: in our test they disconnected each other.
- Realtek: routers that only use 802.11b do not connect since 6.2.
- **Your Wi-Fi password is saved without encryption** (`wifi.ini`). Anyone with the drive can read it.

### AIC8800D80 files

Its nine firmware files are included in the package and installed with the rest. They belong to AICSemi and **their redistribution license is unclear** ([docs/LICENCIAS_v6.md](docs/LICENCIAS_v6.md)).

## Android phone as internet connection (experimental)

In the Manager: **WI-FI → Phone internet over USB**, then restart. Turn on USB tethering on the phone **after** the console has started. It does not run while Wi-Fi is in use or in safe mode. iPhone is not supported.

## Safe start

If two starts in a row do not finish, the next one is minimal: no hooks or drivers, only the log and the Manager. You can force it by holding **LB + RB** while the console starts.

## Known limitations

- Holding RB (leave Aurora) or the Guide button (power off) may count as a short press on controllers that go through AnyLink. Use an Xbox 360 pad for those.
- With t240.xex / 240p Dream active, controllers may not be detected.
- Peer Pressure does not officially support plugins: keep a USB stick with a clean `pploader.ini`.
- Bluetooth audio has some delay, plus whatever your headset adds.
- Chinese: console pop-ups appear in Traditional Chinese unless the console is set to Simplified Chinese. The on-screen keyboard types Latin letters only.
- Update the plugin and the Manager together, from the same version.

## Reporting a problem

Tell us the device and its USB ID if you know it, your console and hack, and attach:

- `Apps\AnyLink 360\AnyLink360.log` (copy it before restarting several times);
- `Apps\AnyLink 360 Manager\manager.log` if the problem is in the Manager;
- the `device_report_*.txt` from the Manager (**Diagnostics → Y**) for a device that does not work.
