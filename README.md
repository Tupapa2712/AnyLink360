<p align="center">
  <img src="assets/bt360_banner.jpg" alt="BT360 — Bluetooth & USB Audio for Xbox 360" width="820" />
</p>

# BT360

**BT360** is a free, open-source plugin and companion app for **Xbox 360** (**ABadAvatar**, **RGH**, and **JTAG**).

Plug a USB Bluetooth adapter into your Xbox 360 to use **Bluetooth controllers**, **wired/wireless USB controllers** (up to **4 players at the same time**), **Bluetooth headphones or speakers**, and **USB headphones, headsets, or speakers** — all managed from a simple Xbox 360 app and right inside the Xbox Guide!

---

> [!NOTE]
> **BT360 is currently in Beta.** Everything is actively being improved based on community testing. If you find any bug or want to report a controller, headset, or Bluetooth adapter, please open an [Issue](https://github.com/Tupapa2712/bt360/issues)!

## What's New in v1.2.0

- **Universal USB Audio Support (USB-A & USB-C):** Plug in standard USB headphones, headsets, speakers, or DACs (USB-A or USB-C) to hear your Xbox 360 games and menus immediately — cleanly separated from Bluetooth Audio in its own tab in the app.
- **Xbox Guide "Audio Devices" Menu (Guide Button → Media):** Open the Xbox Guide, go to **Media → Audio Devices**, and switch output (`Auto / Bluetooth / USB Audio`) or adjust output volume/mute and USB microphone volume/mute with visual bars without leaving your game (or press **`LB + RB + Y`** anytime!).
- **Automatic Bluetooth Adapter Detection on Startup:** Your USB Bluetooth adapter is detected automatically when turning on the console while keeping Xbox 360 Wi-Fi working.
- **Big Plugin Status Banner in BT360 Manager:** Shows a clear green **`BT360 PLUGIN ACTIVE (v1.2.0)`** banner or explains exactly what to fix if `bt360.xex` is not loaded or conflicts with `UsbdSecPatch` / `hiddriver360`.
- **New Guided Windows Installer (`BT360_Installer.exe`):** Install or update step-by-step over **Network/FTP** or **USB drive** (in English, Spanish, Portuguese, and French), with automatic DashLaunch & Aurora detection, `launch.ini.bak` backup, conflict cleanup, and SHA-256 verification.

---

## What It Does

- **Up to 4 Controllers at Once:** Play with up to 4 controllers simultaneously, mixing Bluetooth controllers, USB / 2.4 GHz dongle controllers, and original Xbox 360 controllers.
- **Bluetooth & USB Headphones / Speakers:** Listen to your Xbox 360 games and menus on Bluetooth headphones/speakers (with auto-reconnect) or on any standard USB-A / USB-C headset, DAC, or speaker.
- **Easy Volume & Mic Controls Anywhere:** Adjust volume, switch between Auto / Bluetooth / USB Audio, or mute your audio and USB mic from the **Xbox Guide → Media → Audio Devices**, from the BT360 app, or anytime while playing using controller shortcuts:
  - `LB + RB + D-Pad Up` — Volume Up
  - `LB + RB + D-Pad Down` — Volume Down
  - `LB + RB + D-Pad Left` — Mute / Unmute Audio
  - `LB + RB + Y` — Open Quick Audio & Mic Mixer
- **4 Languages & 4 Color Themes Built In:** The BT360 app defaults to **English** and **Y2K** colors. Press **`Y`** on the Home screen to switch language (**English / Español / Português / Français**) and **`X`** to switch color theme (**Y2K / Green / Blue / Red**) — both save automatically.
- **All-in-One Plugin:** BT360 already includes everything from `UsbdSecPatch` and `hiddriver360` built in — so you can use **Bluetooth controllers, wired USB controllers, USB dongles/receivers, and USB/Bluetooth audio** with just `bt360.xex`.
- **Button Remapping & Vibration Support:** Customize buttons per controller (including clearing buttons to `None`) and enjoy rumble/vibration support on all compatible controllers.

---

## How to Install

> [!IMPORTANT]
> **Do not load `UsbdSecPatch` or `hiddriver360` alongside BT360 in DashLaunch.** BT360 already includes their features built in, so running those extra plugins at the same time is unnecessary and may cause compatibility issues. Remove or disable them in `launch.ini` and use only `bt360.xex`.

Download from the [Releases](https://github.com/Tupapa2712/bt360/releases) page:
- **Easy way (Windows PC):** Run **`BT360_Installer.exe`** — it guides you step by step over **Network/FTP** or **USB drive**, auto-detects DashLaunch (`launch.ini`) and Aurora, backs up `launch.ini.bak`, checks for `UsbdSecPatch` / `hiddriver360` conflicts, and verifies SHA-256 checksums automatically!
- **Manual way:** Copy **`bt360.xex`** (plugin) and **`bt360_manager.xex`** (app) using the steps below.

## Easy Installation (PC Installer via Network / FTP)

You don't need to edit DashLaunch manually. `BT360_Installer.exe` does everything for you.

### Before you start
Make sure your PC and your Xbox 360 are connected to the **same home network**. Both Wi-Fi and Ethernet work, though an **Ethernet cable is recommended** for a faster and more stable connection.

### Step 1: Find your Xbox 360 FTP details in Aurora
1. **Get your IP Address:** On the Aurora home screen, press the **Back** button on your controller. Look at the bottom-left corner of the screen—you'll see your IP address (for example, `192.168.1.50`).
2. **Check your Username & Password:**
   * Press **Start** on your controller.
   * Go to **Modules** → **FTP Server**.
   * Make sure the FTP Server is turned **On** (checked).
   * Note down the **Username** and **Password** shown there (by default, both are usually `xboxftp`).

### Step 2: Run the Installer
1. Open **`BT360_Installer.exe`** on your Windows PC.
2. Select **Network / FTP** mode.
3. Type in the **IP Address**, **Username**, and **Password** from Step 1.
4. Click **Connect** and follow the on-screen steps—the installer will automatically back up your `launch.ini`, find an empty plugin slot, disable conflicting plugins if needed, and copy the files for you.
5. **Restart your Xbox 360** when finished and open **BT360 Manager**.

*(No network on your Xbox 360? You can also select **USB Mode** inside the installer to prepare the files onto a USB flash drive.)*

## Manual Installation (USB / FTP)

### 1. Install the BT360 Plugin
1. Copy `bt360.xex` to the root of your Xbox 360 hard drive (`Hdd1:\bt360.xex`).
2. Open **DashLaunch** (or edit `Hdd1:\launch.ini`) and add it to any free plugin slot:
   ```ini
   [Plugins]
   plugin1 = Hdd1:\bt360.xex
   ```
   *(If `plugin1` is already taken, use `plugin2`, `plugin3`, `plugin4`, or `plugin5`.)*
3. Save `launch.ini` and restart your Xbox 360.

### 2. Install the BT360 App
1. Copy `bt360_manager.xex` to a folder on your hard drive, such as:
   ```text
   Hdd1:\Apps\BT360\bt360_manager.xex
   ```
2. Open it from **Aurora** or **XeXMenu**.

## Post-installation

### 3. Connect Your Controllers & Audio
- **Bluetooth:** Plug in your USB Bluetooth adapter, open **BT360**, press `RB` to go to **Bluetooth**, put your controller or headphones in **pairing mode**, and press **`X`** to scan.
  - *Tip for Original PS3 Controllers:* Plug it into the Xbox 360 with a USB cable for a couple of seconds, then unplug it and press the PS button — it pairs automatically.
- **USB Audio:** Just plug your USB-A or USB-C headset, speaker, or DAC into any Xbox 360 USB port.

---

## Compatibility & Community Testing

### Console Compatibility
- Designed for **any Xbox 360 model** (**Phat, Slim Trinity/Corona, E**) running **RGH**, **JTAG**, or **ABadAvatar** on kernel `2.0.17559.0`.
- Tested directly by the creator on an **Xbox 360 Slim (Corona) with RGH**.

### USB Bluetooth Adapters & USB Audio Devices

Tested on my Xbox; please try it with the adapter you have and report whether it’s compatible by opening an issue, this helps us keep a record of compatibility. BT360 works with standard plug-and-play USB Supports adapters 4.0 through 6.0 and standard USB Audio (UAC 1.0) headsets/speakers/DACs.

| Device | Type | Status | Notes |
| :--- | :--- | :--- | :--- |
| **CSR8510 A10** | Bluetooth 4.0 Adapter | **Working** | Tested and verified (controllers + audio) |
| **USB headphones or speakers** (USB-A / USB-C) | USB Audio Headset | **Working** | Tested and verified (plug & play USB audio) |

**When connecting a Bluetooth dongle, do not use extension cables, as this causes errors, plug it directly into a USB port., If it doesn't detect it, simply unplug and plug it back in while the console is turned on**

### Controllers — Compatibility List
BT360 supports **Bluetooth controllers**, **wired USB controllers**, and **2.4 GHz USB dongle controllers**:

| Controller | Connection | Status |
| :--- | :--- | :--- |
| **Original PS3 (DualShock 3)** | Bluetooth & USB Cable | **Fully Supported & Tested** |
| **GameSir Controllers** | USB Cable & 2.4 GHz Dongle | **Fully Supported & Tested** |
| **Generic Bluetooth Controllers (e.g. Ipega)** | Bluetooth | **Compatible** *(note: some models cannot remap all buttons cleanly due to how they send button signals)* |
| **PlayStation 4 (DualShock 4)** | Bluetooth / USB Cable | **Bluetooth NOT supported in v1.2.0** *(USB cable untested)* |
| **Xbox One S / Xbox Series X\|S** | Bluetooth (BLE) | *Built in — untested, please try and report!* *(Wired USB not supported)* |
| **PlayStation 5 (DualSense)** | Bluetooth & USB Cable | *Built in — untested, please try and report!* |
| **Nintendo Switch Pro** | Bluetooth & USB Cable | *Built in — untested, please try and report!* |
| **Nintendo Wii Remote / Wii U Pro** | Bluetooth | *Built in — untested, please try and report!* |
| **GameCube / PS2 Controllers** | Generic USB HID Adapter | *Generic HID USB adapters only — untested* |

If you try BT360 with any untested controller, USB headset, or Bluetooth dongle, please share how it went in [Issues](https://github.com/Tupapa2712/bt360/issues)!

---

## Transparency & Checksums

- **Full Source Code Included:** All source code for `bt360.xex`, `bt360_manager.xex`, and `BT360_Installer.exe` is published openly here for complete transparency.
- **SHA-256 Checksums:** Every release includes a `SHA256SUMS.txt` file (and hashes in the release notes) so you can verify your downloads.

---

## Credits

Special thanks to the open-source projects and community work that made BT360 possible:

- **[TimeoutTim — usb-audio-x360](https://github.com/TimeoutTim/usb-audio-x360)** — Architectural reference and inspiration for Xbox 360 USB audio and native Xbox Guide Media-tab audio controls
- **[BlueKitchen BTstack](https://github.com/bluekitchen/btstack)** — Bluetooth stack
- **Bluedroid SBC** — Bluetooth audio codec
- **[InvoxiPlayGames — UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch)** — Xbox 360 USB patch research
- **[EinTim23 — hiddriver360](https://github.com/EinTim23/hiddriver360)** & the Xbox 360 Homebrew Community — Controller driver and console research
- **Google Gemini AI** — Most of the code in this project was written with the assistance of Google Gemini.

---

## Disclaimer

**Use at your own risk.** The creator is **not responsible** for bricked consoles, data loss, or any damage to your console or accessories. BT360 was tested only on the creator's own Xbox 360 Slim.

**The code was created and guided with the help of Gemini AI**.

---

## Support the Project

If BT360 is useful to you and you'd like to support future updates, you can buy me a coffee on Ko-fi:

[![Support on Ko-fi](https://img.shields.io/badge/Support%20on-Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/tupapa2712)
