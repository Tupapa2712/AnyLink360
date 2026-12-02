# BT360

**BT360** is a free, open-source Bluetooth & USB controller + wireless Bluetooth audio plugin and companion app for **Xbox 360** consoles (**ABadAvatar / RGH / JTAG**).

Plug a standard USB Bluetooth adapter into your Xbox 360 to connect **Bluetooth controllers**, **USB / 2.4 GHz dongle controllers** (up to **4 players simultaneously**), and **Bluetooth headphones or speakers** — with a clean Xbox 360 Blades interface to pair devices, adjust volume, and remap buttons.

---

## Features

- **Up to 4 Controllers at Once:** Mix and match Bluetooth controllers, wired/2.4 GHz USB controllers, and native Xbox 360 controllers seamlessly across Ports 1–4.
- **Bluetooth Headphones & Speakers (A2DP):** Stream your Xbox 360 game and dashboard audio wirelessly to Bluetooth headphones or speakers, with automatic reconnection on boot.
- **Easy Volume Controls:** Adjust volume or mute from the BT360 app, or anytime **in-game** using quick controller shortcuts:
  - `LB + RB + D-Pad Up` — Volume Up
  - `LB + RB + D-Pad Down` — Volume Down
  - `LB + RB + D-Pad Left` — Mute / Unmute
- **Companion App in 4 Languages:** Includes **English** (default), **Español**, **Português**, and **Français**. Press `Y` on the Home screen to switch languages (saved automatically).
- **Button Remapping & Rumble Test:** Remap buttons per controller, set stick deadzones, apply presets, and test vibration directly from the app.

---

## Easy Installation Guide

BT360 has two files included in the [Releases](https://github.com/Tupapa2712/bt360/releases) page:
1. **`bt360.xex`** — the background **BT360 plugin** (loaded automatically by DashLaunch when your console starts).
2. **`bt360_manager.xex`** — the **BT360 app** (launched from Aurora or XeXMenu to pair devices, remap buttons, and control audio).

### Step 1: Install the BT360 Plugin
1. Download `bt360.xex` from the latest [GitHub Release](https://github.com/Tupapa2712/bt360/releases).
2. Copy `bt360.xex` to the root of your Xbox 360 hard drive (`Hdd1:\bt360.xex`) using FTP or a USB drive.
3. Open **DashLaunch** on your Xbox 360 (or edit `Hdd1:\launch.ini` on your PC) and add `bt360.xex` to an empty plugin slot:
   ```ini
   [Plugins]
   plugin1 = Hdd1:\bt360.xex
   ```
   *(If `plugin1` is already used, put it in `plugin2`, `plugin3`, `plugin4`, or `plugin5`.)*
4. Save `launch.ini` and **reboot** your Xbox 360.

### Step 2: Install the BT360 App
1. Download `bt360_manager.xex` from the same [GitHub Release](https://github.com/Tupapa2712/bt360/releases).
2. Copy it into a folder on your hard drive, for example:
   ```text
   Hdd1:\Apps\BT360\bt360_manager.xex
   ```
3. Launch it from **Aurora** (add `Hdd1:\Apps` to your Content Paths if you haven't already) or directly from **XeXMenu**.

### Step 3: Connect Your Bluetooth Adapter & Devices
1. Plug your USB Bluetooth dongle into any USB port on your Xbox 360.
2. Open the **BT360** app and press `RB` to go to the **Bluetooth** tab.
3. Put your controller, headphones, or speaker into **pairing mode** and press **`X`** to scan.
4. Select your device from the list and press **`A`** to connect!
   - *Tip for Original PS3 DualShock 3:* Plug the PS3 controller into the Xbox 360 via USB cable for a couple of seconds — BT360 automatically pairs it to your Bluetooth dongle. Unplug the cable and press the PS button to play wirelessly!

---

## Hardware Compatibility & Community Testing

### Tested Console
- **Xbox 360 Slim (ABadAvatar, Aurora Dashboard, Kernel `2.0.17559.0`)**
  > BT360 has **only** been tested on the creator's personal Xbox 360 Slim running **ABadAvatar**. Other exploits/modifications (RGH, JTAG), motherboard revisions, and dashboards should work with DashLaunch, but have not been personally tested yet.

### USB Bluetooth Adapters
- **Tested & Confirmed:** **CSR8510 A10 (Bluetooth 4.0)** USB dongle.
- **General Support:** BT360 is designed to work dynamically with standard USB Bluetooth HCI adapters (`Class E0/01/01`, Bluetooth 2.0 / 4.0 / 5.0 / 5.3) that have onboard firmware.
- **Not Yet Supported:** Adapters that require the operating system to upload firmware over USB on every boot (such as some flashless Realtek, Broadcom, or Intel dongles).

### Controllers — Tested & Community Testing Welcome!
BT360 supports **Bluetooth controllers**, **wired USB controllers**, and **2.4 GHz USB dongle controllers**:

| Controller | Connection | Status |
| :--- | :--- | :--- |
| **Original PS3 DualShock 3** | Bluetooth & USB Cable | **Tested & Working** *(generic/clone PS3 pads not yet tested)* |
| **GameSir Controllers** | USB Cable & 2.4 GHz USB Dongle | **Tested & Working** |
| **Xbox One / Xbox Series X\|S** | Bluetooth / USB | *Untested — community feedback welcome!* |
| **PlayStation 5 (DualSense) / PS4 (DualShock 4)** | Bluetooth / USB | *Untested — community feedback welcome!* |
| **Nintendo Switch Pro / Joy-Con** | Bluetooth / USB | *Untested — community feedback welcome!* |
| **Other Generic / 3rd-Party Bluetooth Pads** | Bluetooth | *Untested — community feedback welcome!* |

**Want to help?** If you test BT360 with an **Xbox One**, **Xbox Series X|S**, **PlayStation 5**, **PlayStation 4**, **Nintendo Switch**, or any other Bluetooth/USB controller or dongle, please open an [Issue](https://github.com/Tupapa2712/bt360/issues) to share your results!

---

## Transparency, Source Code & Checksums

- **100% Open Source:** Every line of source code used to build `bt360.xex` and `bt360_manager.xex` is published openly in this repository so anyone can inspect or compile it themselves.
- **Verified Checksums:** Every release includes a `SHA256SUMS.txt` file (and SHA-256 hashes listed directly in the release notes) so you can verify that your downloaded `.xex` files match the official build byte-for-byte.

### Building from Source
Requires the Xbox 360 XDK (`XEDK` environment variable configured):
```bat
:: Build the BT360 plugin (output: build\bt360.xex)
build.bat

:: Build the BT360 app (output: build\bt360_manager.xex)
cd manager
build_manager.bat
```

---

## Credits & Acknowledgments

BT360 stands on the shoulders of incredible open-source projects and Xbox 360 community research:

- **[BlueKitchen BTstack](https://github.com/bluekitchen/btstack)** — Portable Bluetooth host stack (HCI, L2CAP, SDP, HID Host, AVDTP/A2DP).
- **Bluedroid SBC** — SBC audio codec encoder used for low-latency Bluetooth A2DP audio streaming.
- **[InvoxiPlayGames — UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch)** — Inspiration and foundational Xbox 360 USB security research.
- **`hiddriver360` & the Xbox 360 Homebrew Community** — Research and prior work on Xbox 360 USB HID drivers, XInput injection, and kernel audio capture.
- **Google Gemini AI** — In the interest of full transparency, **most of the code in this repository was written with the assistance of Google Gemini**.

---

## Disclaimer

**Use at your own risk.** This software is provided *"as is"*, without warranty of any kind. The creator is **not responsible** for bricked consoles, bans, data loss, or any hardware or software damage resulting from installing or using BT360. This project was tested exclusively on the creator's own Xbox 360 Slim.
