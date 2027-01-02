# Credits and third-party components

AnyLink 360 is created by **Tupapa2712** and **Roasted-Codes**. Its own source code is licensed under
**GPL-3.0-or-later** ([LICENSE](LICENSE)). It exists thanks to the projects below. Each one keeps its
own license and copyright; AnyLink's license does not replace them.

Licenses were checked in each source repository on 2026-12-25. Full notices:
[docs/THIRD_PARTY_NOTICES.txt](docs/THIRD_PARTY_NOTICES.txt). In the release packages they are in
`Apps\AnyLink 360\licenses\`.

## Open license issues

1. **USB Ethernet is GPL-2.0-only.** `src/usb_enet/` and the adapted files `src/usb_enet_hooks.*`,
   `src/usb_enet_bridge.cpp`, `src/usb_enet.h` and `src/usb_enet_logic.h` come from CUsbEnet / NetUsb360.
   GPL-2.0-only is not compatible with GPL-3.0, and both are linked into the same `.xex`. Their license is
   **unchanged**. Pending: their authors relicense that code as GPL-2.0-or-later, or it is rewritten.
   Until then the combined plugin should not be redistributed.
2. **Broadcom Bluetooth firmware (3 `.hcd` files).** The license published with them is a personal,
   non-transferable end-user agreement that allows one backup copy and does not grant redistribution.
   Pending: the maintainer decides whether to remove them from the packages.
3. **ZEFERENCE presets.** Their repository has no license file. AmpJack's notice says that AmpJack's owner
   cleared bundling them.
4. **AIC8800D80 firmware (6 files).** Made by AICSemi, taken from radxa-pkg/aic8800. Its redistribution license is
   unclear. Included in the local test package by the maintainer's decision; **pending before any publication.**

## Code included in AnyLink 360

| Component | Authors | Source | License | Used for |
|---|---|---|---|---|
| AmpJack | Roasted-Codes | [Roasted-Codes/AmpJack](https://github.com/Roasted-Codes/AmpJack) | GPL-3.0-or-later | Xbox One / Series controllers, headset audio and microphone, equalizer, surround, wireless adapter and voice (`src/ampjack/`, `src/ampjack_bridge.cpp`) |
| Xbox360-Series-Controllers-Native | Jacckii | [Jacckii/Xbox360-Series-Controllers-Native](https://github.com/Jacckii/Xbox360-Series-Controllers-Native) | GPL-3.0 | The project AmpJack was forked from |
| xone | Severin von Wnuck-Lipinski (medusalix) and contributors; fork by dlundqvist | [medusalix/xone](https://github.com/medusalix/xone), [dlundqvist/xone](https://github.com/dlundqvist/xone) | GPL-2.0-or-later (headers of the ported files) | Controller protocol and wireless adapter parts in `src/ampjack/core/`, with later fixes from dlundqvist's fork: `a9a3aea`, `a12acfd`, `b41bd89`, `3e0be1e` (Gabriel Aguiar) and part of `3c2073b` |
| mt76 | Felix Fietkau, Lorenzo Bianconi, Stanislaw Gruszka | [openwrt/mt76](https://github.com/openwrt/mt76) | GPL-2.0-or-later (header of the ported file) | Wireless adapter definitions (`src/ampjack/core/mt76_defs.h`), through xone and AmpJack |
| rtw88 | Realtek Corporation; Yan-Hsuan Chuang, Ping-Ke Shih, Larry Finger, Sascha Hauer, Bitterblue Smith, Martin Blumenstingl, Jernej Skrabec, Hans Ulli Kroll, Fiona Klute, Luka Gejak, Michael Straube and contributors | [lwfinger/rtw88](https://github.com/lwfinger/rtw88), `drivers/net/wireless/realtek/rtw88` in Linux | BSD-3-Clause (chosen from GPL-2.0 OR BSD-3-Clause) | Realtek Wi-Fi adapters: chip and USB code in `src/wifi/rtw88/`, and the chip tables `firmware/wifi/*_tables.bin` |
| mt76 (Wi-Fi) | Felix Fietkau, Lorenzo Bianconi, Stanislaw Gruszka, MediaTek Inc. and contributors | [openwrt/mt76](https://github.com/openwrt/mt76), commit `ddead0a725de` | BSD-3-Clause-Clear (header of each ported file) | MediaTek Wi-Fi adapters (MT7921AU and MT7612U): chip and USB code in `src/wifi/mt76/`. Nothing from its GPL-2.0-only `mt76x0` folder |
| Rock Band 4 guitar support | NinjaStyle82 | [pull request #69](https://github.com/Tupapa2712/AnyLink360/pull/69) | GPL-3.0-or-later (contributed to AnyLink 360) | PDP Riffmaster and other Xbox One guitars: start-up, buttons, whammy and tilt (`src/ampjack/core/gip.c`, `src/ampjack_bridge.cpp`, `src/xinput_virtual.cpp`) |
| micro-ecc | Kenneth MacKay | [kmackay/micro-ecc](https://github.com/kmackay/micro-ecc) | BSD-2-Clause | Controller handshake cryptography (`src/ampjack/micro-ecc/`) and the P-256 arithmetic of WPA3 (`src/wifi/wifi_p256.cpp`) |
| hiddriver360 | EinTim23 | [EinTim23/hiddriver360](https://github.com/EinTim23/hiddriver360) | GPL-3.0 | USB driver structure layouts (`src/ampjack/xbox360/usbd.h`) and the USB / XInput route used by AmpJack. Its bundled rapidjson is not included |
| X360Remap | HB-Agadir and contributors | [HB-Agadir/x360remap](https://github.com/HB-Agadir/x360remap) | GPL-3.0 | Direct aim: camera-line engine and camera list (`src/mousehook/`) |
| Xenia and Xenia Canary Mousehook | Ben Vanik and Xenia contributors; Clippy95, marinesciencedude | [xenia-canary](https://github.com/xenia-canary/xenia-canary), [Clippy95](https://github.com/Clippy95/xenia-canary-mousehook), [marinesciencedude](https://github.com/marinesciencedude/xenia-canary-mousehook) | BSD-3-Clause | Part of the camera data, imported through X360Remap (`src/mousehook/camera_known.cpp`) |
| CUsbEnet | proferabg | [proferabg/CUsbEnet](https://github.com/proferabg/CUsbEnet) | **GPL-2.0-only** | USB Ethernet (`src/usb_enet/` and the adapted files listed above) |
| NetUsb360 | marcusisdahl | [marcusisdahl/NetUsb360](https://github.com/marcusisdahl/NetUsb360) | **GPL-2.0-only** | USB Ethernet, fork of CUsbEnet used as the base |
| xkelib | [cOz] | `src/usb_enet/xkelib/` (bundled with CUsbEnet) | MIT | Kernel and XAM declarations for USB Ethernet |
| UsbdSecPatch | InvoxiPlayGames | [InvoxiPlayGames/UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch) | MIT | USB authentication patch (`src/xbox_hooks.cpp`) |
| XInputCapsPatch | dispew | [dispew/XInputCapsPatch](https://github.com/dispew/XInputCapsPatch) | MIT | Controller capabilities patch (`src/xbox_hooks.cpp`) |
| XboxTLS | Jakob Rangel | [JakobRangel/XboxTLS](https://github.com/JakobRangel/XboxTLS) | MIT | HTTPS in the Manager (`third_party/XboxTLS/`) |
| BearSSL | Thomas Pornin | [bearssl.org](https://www.bearssl.org/) | MIT | TLS and SHA-256 in the Manager (`third_party/XboxTLS/SSL/`), with its later fix `7bea48e` |
| QR Code generator 1.8.0 | Project Nayuki | [nayuki/QR-Code-generator](https://github.com/nayuki/QR-Code-generator) | MIT | QR code of the problem report (`third_party/qrcodegen/`) |
| stb_image | Sean Barrett and contributors | [nothings/stb](https://github.com/nothings/stb) | MIT or public domain | Images in the Manager (`manager/stb_image.h`) |

## Manager sounds

Original to this project, GPL-3.0-or-later like the rest of the source. `scripts/gen_ui_sounds.py` computes them from
sine waves (no recordings, no samples, nothing taken from Microsoft or any other brand) and writes `manager/ui_sounds_data.h`.

## Dashboard images (`aurora_assets/propuesta_v6/`)

Original to this project, GPL-3.0-or-later. `scripts/gen_dash_art.py` draws them; no Microsoft, Xbox or other brand logos.
In the package since 6.0.

| Component | Author | Source | License | Used for |
|---|---|---|---|---|
| Chakra Petch SemiBold | The Chakra Petch Project Authors | [m4rc1e/Chakra-Petch](https://github.com/m4rc1e/Chakra-Petch) | SIL OFL 1.1 (`tools/_art_src/fonts/OFL.txt`) | Name and titles, drawn as shapes |
| Barlow SemiBold | The Barlow Project Authors | [jpt/barlow](https://github.com/jpt/barlow) | SIL OFL 1.1 (same file) | Small text, drawn as shapes |
| Aurora asset format | jrobiche | [xbox360-aurora-developer-documentation](https://github.com/jrobiche/xbox360-aurora-developer-documentation) | Facts only, no code | Writing `.asset` files (`scripts/dash_asset.py`) |

## Data and firmware

| Component | Owner | Source | License | Used for |
|---|---|---|---|---|
| SADIE II HRTF database (subject D1) | University of York, AudioLab; C. Armstrong, L. Thresh, D. Murphy, G. Kearney | [SADIE II](https://www.york.ac.uk/sadie-project/database.html) | Apache-2.0 | Headphone surround table, modified by AmpJack (`src/ampjack/xbox360/surround_tab.h`) |
| The ZEFERENCE presets | ZaliaS | [XxUnkn0wnxX/TheZEFERENCE](https://github.com/XxUnkn0wnxX/TheZEFERENCE) | No license file (see issue 3) | Equalizer presets (`xw.presets`) |
| Realtek Bluetooth firmware | Realtek Semiconductor | [linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git) | Proprietary, redistributable in binary form | `firmware/rtl*` |
| Realtek Wi-Fi firmware | Realtek Semiconductor | linux-firmware, `rtw88/`, commit `6569e83cfaab` | Proprietary, redistributable in binary form, unmodified | `firmware/wifi/rtw*_fw.bin` |
| MediaTek Wi-Fi firmware | MediaTek Inc. | linux-firmware, `mediatek/`, commit `6569e83cfaab` | Proprietary, redistributable, unmodified; may not be placed under the GPL | `firmware/wifi/WIFI_*MT7961*.bin`, `firmware/wifi/mt7662u*.bin` |
| Intel Bluetooth firmware | Intel Corporation | linux-firmware | Proprietary, redistributable in binary form | `firmware/ibt-*` |
| MediaTek Bluetooth firmware | MediaTek Inc. | linux-firmware | Proprietary, redistributable; may not be placed under the GPL | `firmware/mt76*`, `firmware/BT_RAM_CODE_*` |
| AIC8800D80 firmware | AICSemi | [radxa-pkg/aic8800](https://github.com/radxa-pkg/aic8800), commit `d0b8883c`, `src/USB/driver_fw/fw/aic8800D80/`; the `_mcu1` files from [shenmintao/aic8800d80](https://github.com/shenmintao/aic8800d80), branch `legacy-mcu1`, commit `13c0c775` | Unclear (see issue 4) | `fw*_8800d80*.bin`, `fmacfw_8800d80*.bin` in the packages; not in git |
| Broadcom Bluetooth firmware | Broadcom Corporation | [winterheart/broadcom-bt-firmware](https://github.com/winterheart/broadcom-bt-firmware) (files are identical) | Proprietary end-user agreement (see issue 2) | `firmware/BCM*.hcd` |

The firmware files are separate data that the adapter runs. They are **not** covered by the GPL.
The Xbox Wireless Adapter firmware (Microsoft) is not included; the user downloads it from Microsoft.

- **[wireless-regdb](https://git.kernel.org/pub/scm/linux/kernel/git/wens/wireless-regdb.git)** (Luis R. Rodriguez,
  Johannes Berg, Michael Green and contributors, ISC): Wi-Fi channels and power limits by country, summarised
  in `src/wifi/wifi_regdb.h`.
- **[btmtk](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/tree/drivers/bluetooth/btmtk.c)**
  (Sean Wang, Mark Chen, MediaTek Inc., ISC): reference for the MediaTek Bluetooth firmware loader (`src/bt_chipset_mediatek.cpp`): registers,
  WMT commands and file layout. The code is AnyLink's own.

## Compatibility and facts, without copied code

- **[btusb](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/tree/drivers/bluetooth/btusb_main.c)**
  (Marcel Holtmann and contributors, GPL-2.0-or-later): VID:PID of Bluetooth adapters and the version facts that tell a CSR clone apart
  (`src/bt_chipset_mediatek.cpp`, `src/usb_hci_core.cpp`, `src/bt_chipset.cpp`). No code copied.
- **[pploader](https://github.com/proferabg/pploader)** (proferabg, MIT): AnyLink's Peer Pressure build is
  loaded by it, and the Manager and installer edit its `pploader.ini`. Its notice is in the third-party notices.
- **[Peer Pressure](https://github.com/grimdoomer/Xbox360PeerPressure)** (grimdoomer): the exploit that
  build runs on.
- **[SDL](https://github.com/libsdl-org/SDL)** (Sam Lantinga and contributors, zlib): lists of device
  VID:PID (`src/hid_device_class_policy.h`, and the arcade sticks in `manager/pad_art.cpp`), and two pieces converted from it: the controller type
  table (`src/pad_types_sdl.h`, from Valve's `controller_list.h`), the Switch HD rumble table and encoding
  (`src/rumble_hd.h`), under the zlib license (`third_party/licenses/Zlib-SDL.txt`). Its rumble packets and start-up
  sequences are also a reference for `src/rumble_proto.h` and `src/ampjack/core/gip.c`.
- **[SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB)** (its contributors, zlib): the known
  controller list (`pads.db`), converted by `scripts/gen_pad_base.py`. Notice in
  `third_party/licenses/Zlib-SDL_GameControllerDB.txt`.
- **[raphnet](https://www.raphnet.net/)** (Raphaël Assénat) and the public [USB ID list](http://www.linux-usb.org/usb.ids): which USB IDs are its
  Wii adapters (`src/usb_filter.cpp`). His [wusbmote](https://github.com/raphnet/wusbmote) firmware (GPL-2.0-or-later) was only consulted; no code copied.
- Public specifications: **Remote NDIS** (Microsoft) and **CDC, ECM and NCM** (USB Implementers Forum), for the phone
  network driver (`src/wifi/usb_tether*`). It is AnyLink's own code; no other driver was used.
- **[OEMDrivers](https://oemdrivers.com/devid/usb-vid_33fa-pid_0012)** and a
  [Fedora forum thread](https://discussion.fedoraproject.org/t/ugreen-bt701-bluetooth-6-0-adapter/188126): USB IDs of UGREEN Bluetooth 6.0
  adapters (`docs/extra/SIN_DATOS.md`).
- **[WiiBrew](https://wiibrew.org/wiki/Wiimote)** (its contributors), and the Linux `hid-wiimote` driver
  (David Herrmann, GPL-2.0-or-later): protocol facts of the Wii Remote and its extensions (`src/wii_ext.h`).
  No code copied.
- **[HarissaCube](https://github.com/kernel64/HarissaCube)** (kernel64, GPL-2.0-only): facts only, its Title ID and
  default controls (`src/pad_modes.cpp`). No code copied.
- **[RetroBat](https://github.com/RetroBat-Official)** and Batocera: the idea of automatic mapping and of the
  "press each button" wizard, the input names of EmulationStation (MIT, Alec Lofquist) and the layout of its
  `es_input.cfg`. No code or data copied.
- **[hiddriver360](https://github.com/EinTim23/hiddriver360)** (EinTim23, GPL-3.0), [PR 123](https://github.com/EinTim23/hiddriver360/pull/123)
  by **armabpnewhavenboi**: found that the console rejects wired reports longer than 20 bytes, and the one-instruction fix
  (`src/xbox_hook_policy.h`).
- **hid-bigbenff** in Linux (Hanno Zulla, GPL-2.0-or-later) and a capture in the [GIMX forum](https://gimx.fr/forum/viewtopic.php?t=2589):
  vibration format of the PowerA PS3 receiver. Facts only.
- **[space-penguin](https://github.com/PlepperGuy/space-penguin)** (PlepperGuy, MIT) and
  [flydigi-spacestation-linux](https://github.com/JochemKuipers/flydigi-spacestation-linux) (JochemKuipers): battery request, battery scale and
  report size of Flydigi pads. Facts only, no code.
- **[Linux kernel](https://github.com/torvalds/linux)** HID and xpad drivers (their authors, GPL-2.0-or-later): facts
  only, no code copied. Vibration packets of DragonRise, GreenAsia, PantherLord, SmartJoy, Mayflash, Betop, Mega World,
  Zeroplus and Logitech pads, how long each pad keeps vibrating, and what third-party Xbox One pads need to start.
- **[PlasticBand](https://github.com/TheNathannator/PlasticBand)** (TheNathannator, documentation under
  CC BY-SA 4.0): instrument VID:PID and button facts, and the Xbox One guitar report and pickup switch
  values (`src/gip_guitar_policy.h`).
- **[x360db](https://github.com/xenia-manager/x360db)** (xenia-manager) and the Xenia
  **[game-compatibility](https://github.com/xenia-project/game-compatibility)** and
  **[Canary](https://github.com/xenia-canary/game-compatibility)** lists: title IDs of the Rock Band and
  Guitar Hero games (`src/gip_guitar_policy.h`).
- **[rtw88](https://github.com/lwfinger/rtw88)** (listed above; its code is also included), **[mt76](https://github.com/openwrt/mt76)**
  (listed above; its code is also included) and
  **[aic8800](https://github.com/radxa-pkg/aic8800)** (AICSemi, packaged by Radxa; license unclear, see
  [docs/LICENCIAS_v6.md](docs/LICENCIAS_v6.md)): USB VID:PID of Wi-Fi adapters (`src/wifi/wifi_device_db.h`).
  aic8800 is also the reference for the AIC8800D80 firmware loading protocol and for its Wi-Fi messages, frame
  formats and tuning values, on which AnyLink's own loader and Wi-Fi driver (`src/wifi/aic8800/`,
  `src/bt_chipset_aic.cpp`) are based. Its AIC8800D80 firmware is included in the local package (see issue 4).
- **[CUsbEnet](https://github.com/proferabg/CUsbEnet)** (proferabg) and
  **[NetUsb360](https://github.com/marcusisdahl/NetUsb360)** (marcusisdahl), GPL-2.0-only: facts about the
  kernel 17559 network interface (ordinals, structures, behaviour) written down in `docs/wifi/NET_BRIDGE.md`.
  The Wi-Fi network bridge (`src/wifi/net_bridge*`, `src/nic_arbiter.*`) was written from that document and
  contains none of their code.
- Linux usb-storage and FreeBSD commit messages and an [OpenWrt forum thread](https://forum.openwrt.org/t/solved-realtek-usb-wi-fi-shows-as-0bda-1a2b-disk-no-radio-switches-to-0bda-c812-rtl8822cu/252473):
  that Realtek adapters in CD mode are `0BDA:1A2B` and change with a normal eject (`docs/wifi/RTW88.md`).
- OpenWrt forum threads ([1](https://forum.openwrt.org/t/mediatek-wifi-usb-dongle-that-start-as-cdrom/80741),
  [2](https://forum.openwrt.org/t/solved-cf-wu782ac-mt7612un-with-raspberry-pi-4/117569)) and a
  [linux-wireless message](https://lore.kernel.org/all/b73c22b0e972cac799ccab0d5ea39a273e464676.camel@redhat.com/T/):
  that MT7612U adapters in CD mode are `0E8D:2870` and change with a normal eject (`docs/wifi/MT76.md`).
- **[AIC8800D80](https://github.com/olamellberg/AIC8800D80)** (Ola Mellberg, MIT): the SCSI command that
  switches the `1111:1111` "88M80" clone, and how to recognise it (`src/wifi/usb_modeswitch.cpp`).
- **[aic8800d80](https://github.com/shenmintao/aic8800d80)** (shenmintao), the
  **[USB-WIFI6-5G guide](https://www.olimex.com/Products/USB-Modules/WiFi/USB-WIFI6-5G/resources/AICSemi-a69c-8d81-Olimage-guide.pdf)**
  (Olimex) and **[aic8800d81-linux-bluetooth](https://github.com/wilodxd/aic8800d81-linux-bluetooth)**
  (wilodxd): which AIC8800 adapters switch with a normal eject, their USB identities and interfaces
  (`docs/wifi/ARQUITECTURA.md`).
- **[hostap / wpa_supplicant](https://w1.fi/)** (Jouni Malinen and contributors, BSD-3-Clause): reference for
  the behaviour of AnyLink's own WPA2 supplicant (`src/wifi/wifi_supplicant.cpp`), WPA3 SAE hash-to-element
  (`src/wifi/wifi_sae.cpp`) and protected management frames, and EAPOL-Key messages, SAE and BIP vectors used
  in the host tests.
- **[Wireshark](https://gitlab.com/wireshark/wireshark)** (GPL-2.0-or-later) sample captures
  `wpa-Induction.pcap.gz` and `wpa2-psk-mfp.pcapng.gz`, the CCMP vectors in
  **[FreeBSD](https://cgit.freebsd.org/src/tree/tools/regression/net80211/ccmp/test_ccmp.c)**'s `test_ccmp.c`
  (Sam Leffler, BSD-3-Clause or GPL-2.0) and the example hash of
  **[hashcat](https://github.com/hashcat/hashcat)** (MIT): host tests only (`tests/host/wifi_vectors.h`,
  `tests/host/test_wifi_wpa2.cpp`).
- **[Blue360](https://github.com/sebastian09781/Blue360)** (Juan Sebastian Rodriguez Casas, sebastian09781, MIT):
  Bluetooth research and reference. From its commit `5f62289`, the button order and test descriptors of two USB pads
  (`src/hid_parse.cpp`, `tests/host/test_pad_layouts.cpp`); from `4421606`, the idea of repeating the start-up
  commands of a Bluetooth pad. No code copied, and nothing from its `third_party/btstack`.
- The **[bt360 fork](https://github.com/TommyNps/bt360-main_clone_fix-1.0)** (TommyNps): Bluetooth reference.

## Ideas

- **HG-ERIK** ([Bluetooth-Only-AnyLink](https://github.com/HG-ERIK/Bluetooth-Only-AnyLink)): ideas for
  keeping Bluetooth LE links alive and for a problem report with a QR code. AnyLink implements them
  independently, from the Bluetooth specification and its own design. **No code from that fork is included.**

## Reports, logs and analysis

GitHub users whose issues or comments carried logs or analysis (public user names):

ANmatri, AbrahamOro, Africanized, AikyDJ, Dmitry256, ExplosiveGeek77, Galaazzz, MeLikeWannaKissBoys, RussianOPS,
Shadow36017, WickedSnow, avshalombegler, canjeas, cupheadc765-svg, dracondarks-ui, edmroar-cpu, eljefe0000,
grctest, guitonho642, hj442257jjk, matkds, senwelll, shakyitunes, thedjnK, vedeoliveira,
CoffeeMan235, Gazze05, nobodys-coder.

Reddit users whose reports are behind changes or diagnostics in v6.0: -LightMyWayHome-, Anuak7, Content-Mark-2830,
DGKYNG1, Far-Lengthiness8497, seba89ice, xxmarkallenxx.

In particular:

- **xegexa** ([#98](https://github.com/Tupapa2712/AnyLink360/pull/98), [#99](https://github.com/Tupapa2712/AnyLink360/pull/99), [#100](https://github.com/Tupapa2712/AnyLink360/pull/100), [#101](https://github.com/Tupapa2712/AnyLink360/pull/101), [#102](https://github.com/Tupapa2712/AnyLink360/pull/102)): dashboard on exit, menu highlight, and the Wi-Fi speed, password and 2.4 GHz join fixes, integrated in v6.2.
- **AbrahamOro** ([#87](https://github.com/Tupapa2712/AnyLink360/pull/87)): faster start of wired Switch Pro controllers, integrated in v6.2.
- **kartavkun** ([#104](https://github.com/Tupapa2712/AnyLink360/pull/104)): reported adapters that share their Bluetooth LE buffers; fixed in v6.2 in a different way.
- **nobodys-coder** ([#73](https://github.com/Tupapa2712/AnyLink360/issues/73)): found why an adapter plugged in at power on was missed.
- **ANmatri** ([#48](https://github.com/Tupapa2712/AnyLink360/issues/48)): analysis with a diff for Bluetooth LE and firmware loading, integrated in v5.0.
- **matkds** (#48): analysis of Realtek firmware that was never found.
- **avshalombegler** ([#42](https://github.com/Tupapa2712/AnyLink360/issues/42), [#43](https://github.com/Tupapa2712/AnyLink360/issues/43)): detailed reports on settings storage and CSR8510 adapters.
- **shakyitunes** ([#53](https://github.com/Tupapa2712/AnyLink360/issues/53)): root-cause analysis and patch for the ShanWan adapter, tested by hand on their console. Its code is in `src/usbd_cfglen_policy.h` (off by default).

- **JustGillin** ([Omni360](https://github.com/JustGillin/omni360), AGPL-3.0): its source identifies title `0xFFFF011D` as DashLaunch. Only that fact is used; no code was copied.
- **Noto Sans SC** ([Google Fonts](https://github.com/google/fonts/tree/main/ofl/notosanssc), SIL OFL 1.1): Chinese characters of the Manager.
- **Boutique Bitmap 9x9** ([Cen-cyun Liu and Luke Liu](https://github.com/scott0107000/BoutiqueBitmap9x9)): Chinese characters of the Guide panel.
- **OpenCC** ([BYVoid](https://github.com/BYVoid/OpenCC), Apache-2.0): used at build time to choose traditional characters for console notices.

Thanks also to everyone who tested builds. If a credit is missing or wrong, please open an issue.
