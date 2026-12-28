# AnyLink 360 v6.0 - Compatibility and known limitations

**Version 6.0 has been tested on one console so far** (RGH with Aurora, AIC8800D80 Wi-Fi + Bluetooth adapter). The short tables are in the [README](README.md#compatibility). This page has the details.

| Status | What it means |
|---|---|
| Works | Someone confirmed it on a real console, **with 5.3 or earlier**. Please check it again with 6.0. |
| Works with limits | Confirmed with 5.3 or earlier, with a known problem. |
| Testing | AnyLink supports it, but we have no confirmation. |
| Does not work | Known not to work. |

## Consoles

| Setup | Plugin file | Status | Note |
|---|---|---|---|
| RGH / JTAG / RGH3, kernel 17559 | `AnyLink360_RGH.xex` | Works | |
| ABadAvatar + XeUnshackle | `AnyLink360_XeUnshackle.xex` | Works | |
| Console without a hard drive (`Usb0:`) | the one for your console | Works | One user report. |
| Peer Pressure + pploader | `AnyLink360_PeerPressure.xex` | Testing | Experimental. One user reports it does not work (#64). |
| Kernels 17349 and 17511 | the one for your console | Testing | |
| Cloud gaming (GodStix / NexusPlay) | the one for your console | Testing | Needs Cloud Gaming Mode. **Turn the console off completely afterwards**: leaving straight back can end in a red light. |

## Other plugins

The Manager and the PC installer list the plugins they know. Nothing is removed from `launch.ini` or `pploader.ini` unless you tick it, and a `.bak` copy is kept.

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
| Xbox One / Series by cable | Works with limits | Some Series pads froze the console (#37). |
| Xbox One / Series by Bluetooth | Testing | #46. |
| Xbox Wireless Adapter for Windows | Works with limits | Needs a file from Microsoft (the PC installer can download it). One user paired the pad on a PC first (#49). |
| PlayStation 3 pads (DualShock 3) | Testing | Plug in by cable once to pair by Bluetooth. |
| HORI Pad 3 Turbo | Works | By cable. |
| DualShock 4 | Works with limits | Cable and Bluetooth. PS button problems in some menus (#35). |
| DualSense / DualSense Edge | Works with limits | By cable; some disconnect on their own (#44). Bluetooth: testing. |
| Switch Pro (third-party), by cable | Works | |
| Switch Pro (Nintendo), Joy-Con | Testing | Vibration is new and feels different. |
| NexiGo NS32 (`057E:2009`) | Testing | Connected and disconnected in a loop before (#55). |
| Wii Remote with Nunchuk, Classic Controller or Classic Controller Pro | Testing | No pointer, no MotionPlus. Shaking and tilting can act as a button or stick (off by default). See [docs/MANDOS_WII_GC.md](docs/MANDOS_WII_GC.md) (Spanish). |
| Wii U Pro Controller | Testing | |
| GameCube adapter (`057E:0337`) | Testing | Up to four players. WaveBird has no vibration. |
| Other GameCube adapters in PC mode | Testing | Seen as a generic pad. Use the "Wii U" switch if there is one. |
| raphnet Wii adapters | Testing | Classic Controller and Wii guitars. |
| 8BitDo, GameSir, Flydigi, EasySMX (incl. X05 Pro), Razer, other pads | Testing | Depends on model and mode. Open reports: #38, #40, #51, #65, #70, #71. |
| iPega PG-9218 (ShanWan dongle) | Works with limits | Takes 10 to 15 seconds after start (#24). |
| PowerA PS3 wireless receiver (`20D6:576D`) | Testing | Buttons work. Vibration is new in 6.0 and not confirmed on a console (#60). |
| Orbita OT-PCG19 (`20BC:5500`) | Testing | #61. |
| Fantech Revolver II | Testing | Buttons were mixed up before (#32, #45). |
| ShanWan Twin (`2563:0555`) | Does not work | Optional fix, off by default: `usbd_cfglen_patch=1` in `config.ini` (#53). Not confirmed. |
| Arc arcade controller | Testing | We need a log. If it is not seen, try `hid_generic=1`. |
| Unknown pads | Testing | 6.0 has automatic mapping for 381 more models. If buttons change for the worse, turn off the known controller list in the Manager. |
| PDP Riffmaster and other Rock Band 4 Xbox guitars | Testing | The author of [PR #69](https://github.com/Tupapa2712/AnyLink360/pull/69) got the Riffmaster working in Guitar Hero II, III and Rock Band menus with their own change on 5.3. The 6.0 code has not been run on a console. |
| PS3 and Wii guitars and drums, wheels, pedals | Testing | Calibrate wheels in the Manager. No force feedback. No Guitar Hero Live. |
| Keyboard and mouse | Testing | |
| Direct aim with the mouse | Testing | Offline, listed games only. Off by default. |
| Bluetooth headsets and speakers | Testing | |
| USB headsets and sound cards (stereo, 5.1, 7.1) | Testing | C-Media `0D8C:0014` did not come back after a restart in 5.3 (#38); changed in 6.0, not confirmed. |
| USB network adapter RTL8153 (`0BDA:8153`) | Works with limits | Can hang behind a hub (#59). |
| Other USB network adapters | Testing | List below. |
| Android phone as internet (USB cable) | Testing | Off by default. |

## Bluetooth adapters

**TP-Link UB500**, **TP-Link UB5A** and **Realtek `2550:8761`** work (reports with earlier versions). **CSR 4.0 clones** work with limits. A **TP-Link UB600** that is plugged in before power on was not found (#73); 6.0 changes this, not yet confirmed. Everything else is **Testing**: any adapter with the standard Bluetooth interface is tried.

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
| **UGREEN Bluetooth 6.0** (Barrot) `33FA:0012` | Testing: we need a log from someone who has one. |

The UGREEN BT701 (`0A12:4007`) is a USB sound card with its own Bluetooth inside, not a Bluetooth adapter.

## USB network adapters

Turn them on in the Manager (USB Ethernet). Only these are used:

| Chip | USB IDs | Status |
|---|---|---|
| Realtek RTL8153 / RTL8153B | `0BDA:8153`, `2357:0601`, `2357:0602`, `04E8:A101`, `13B1:0041`, `0955:09FF`, `2001:B301`, `413C:B097`, `0B05:1976`, `20F4:E02B`, `20F4:E02C`, `17EF:304F`, `17EF:3054`, `17EF:3062`, `17EF:3069`, `17EF:3082`, `17EF:3098`, `17EF:7205`, `17EF:720C`, `17EF:7214`, `17EF:721E`, `17EF:A359`, `17EF:A387` | `0BDA:8153` works with limits; the rest: testing |
| ASIX AX88179, AX88179A/B, AX88772D, AX88279 | `0B95:1790`, `04B4:3610`, `2001:4A00`, `0DF6:0072`, `04E8:A100`, `17EF:304B`, `050D:0128`, `0930:0A13`, `0711:0179`, `07C9:000E`, `07C9:000F`, `07C9:0010` | Testing, including revision 0200 (AX88179A/B) |
| ASIX AX88178A | `0B95:178A` | Testing |
| ASIX AX88178 | `0B95:1780`, `08DD:0114`, `0411:006E`, `0DF6:0056`, `0DF6:061C`, `0789:0160`, `1737:0039`, `04BB:0930`, `050D:5055`, `14EA:AB11` | Testing |

## Wi-Fi (experimental)

**Only the AIC8800D80 has been confirmed on a console** (6.0, RGH): it connects on 5 GHz with about 5 Mbps download. The other chips have not been tested. Wi-Fi is off by default. Turn it on in the Manager, in **WI-FI**.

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
- One Wi-Fi adapter at a time. A USB network cable adapter goes first.
- **Your Wi-Fi password is saved without encryption** (`wifi.ini`). Anyone with the drive can read it.

### AIC8800D80 files

Its nine firmware files are included in the package and installed with the rest. They belong to AICSemi and **their redistribution license is unclear** ([docs/LICENCIAS_v6.md](docs/LICENCIAS_v6.md)).

## Android phone as internet connection (experimental)

In the Manager: **WI-FI → Phone internet over USB**, then restart. Turn on USB tethering on the phone **after** the console has started. It does not run while Wi-Fi is in use, in safe mode or in Cloud Gaming Mode. iPhone is not supported.

## Safe start

If two starts in a row do not finish, the next one is minimal: no hooks or drivers, only the log and the Manager. You can force it by holding **LB + RB** while the console starts.

## Known limitations

- Holding RB (leave Aurora) or the Guide button (power off) may count as a short press on controllers that go through AnyLink. Use an Xbox 360 pad for those.
- With t240.xex / 240p Dream active, controllers may not be detected.
- Peer Pressure does not officially support plugins: keep a USB stick with a clean `pploader.ini`.
- Bluetooth audio has some delay, plus whatever your headset adds.
- Update the plugin and the Manager together, from the same version.

## Reporting a problem

Tell us the device and its USB ID if you know it, your console and hack, and attach:

- `Apps\AnyLink 360\AnyLink360.log` (copy it before restarting several times);
- `Apps\AnyLink 360 Manager\manager.log` if the problem is in the Manager;
- the `device_report_*.txt` from the Manager (**Diagnostics → Y**) for a device that does not work.
