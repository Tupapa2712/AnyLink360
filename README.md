<p align="center">
  <img src="assets/bt360_banner.jpg" alt="BT360 — Bluetooth for Xbox 360" width="820" />
</p>

# BT360

**BT360** is a free, open-source plugin and companion app for **Xbox 360** (**ABadAvatar**, **RGH**, and **JTAG**).

Plug a USB Bluetooth adapter into your Xbox 360 to use **Bluetooth controllers**, **wired/wireless USB controllers** (up to **4 players at the same time**), and **Bluetooth headphones or speakers** — all managed from a simple Xbox 360 app.

---

> [!NOTE]
> **BT360 is currently in Beta.** Everything is actively being improved based on community testing. If you find any bug or want to report a controller or Bluetooth adapter, please open an [Issue](https://github.com/Tupapa2712/bt360/issues)!

## What's New in v1.1.0

- **Fixed PS3 Controller Cable Freeze:** Plugging in or unplugging a PlayStation 3 (DualShock 3) controller with a USB cable no longer freezes the Xbox 360.
- **Console Wi-Fi Stays Working:** Your Xbox 360's Wi-Fi continues working normally alongside your Bluetooth adapter.
- **PlayStation 4 & More Bluetooth Controllers:** Now detects **PS4 (DualShock 4)** controllers and more generic Bluetooth controllers (such as **Ipega**).
- **Better Bluetooth Adapter Support:** Improved compatibility with more USB Bluetooth adapters (Bluetooth 3.0 to 5.x/6.0).

---

## What It Does

- **Up to 4 Controllers at Once:** Play with up to 4 controllers simultaneously, mixing Bluetooth controllers, USB / 2.4 GHz dongle controllers, and original Xbox 360 controllers.
- **Bluetooth Headphones & Speakers:** Listen to your Xbox 360 games and menus wirelessly on Bluetooth headphones or speakers, with automatic reconnection when you turn on the console.
- **Easy Volume Controls:** Adjust volume or mute from the BT360 app, or anytime while playing using controller shortcuts:
  - `LB + RB + D-Pad Up` — Volume Up
  - `LB + RB + D-Pad Down` — Volume Down
  - `LB + RB + D-Pad Left` — Mute / Unmute
- **4 Languages & 4 Color Themes Built In:** The BT360 app defaults to **English** and **Y2K** colors. Press **`Y`** on the Home screen to switch language (**English / Español / Português / Français**) and **`X`** to switch color theme (**Y2K / Green / Blue / Red**) — both save automatically.
- **All-in-One Plugin:** BT360 already includes everything from `UsbdSecPatch` and `hiddriver360` built in — so you can use **Bluetooth controllers, wired USB controllers, and USB dongles/receivers** with just `bt360.xex`.
- **Button Remapping & Vibration Support:** Customize buttons per controller and enjoy rumble/vibration support on all compatible controllers (controllers without built-in vibration motors simply won't vibrate). You can also test vibration directly from the app.

---

## How to Install

> [!IMPORTANT]
> **Do not load `UsbdSecPatch` or `hiddriver360` alongside BT360 in DashLaunch.** BT360 already includes their features built in, so running those extra plugins at the same time is unnecessary and may cause compatibility issues. Remove or disable them in `launch.ini` and use only `bt360.xex`.

Download the two files from the [Releases](https://github.com/Tupapa2712/bt360/releases) page:
- **`bt360.xex`** — the **BT360 plugin** (runs in the background)
- **`bt360_manager.xex`** — the **BT360 app** (for pairing devices, volume, and button remapping)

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

### 3. Pair Your Controllers & Audio
1. Plug your USB Bluetooth adapter into any Xbox 360 USB port.
2. Open **BT360**, press `RB` to go to **Bluetooth**, put your controller or headphones in **pairing mode**, and press **`X`** to scan.
3. Pick your device from the list and press **`A`** to connect.
   - *Tip for Original PS3 Controllers:* Plug it into the Xbox 360 with a USB cable for a couple of seconds, then unplug it and press the PS button — it pairs automatically!

---

## Compatibility & Community Testing

### Console Tested
- **Xbox 360 Slim (Corona) with RGH**
  > BT360 is designed for **RGH**, **JTAG**, and **ABadAvatar** consoles, but it has **only** been tested on the creator's own **Xbox 360 Slim (Corona) with RGH**.

### USB Bluetooth Adapters — Compatibility List
BT360 works with standard plug-and-play USB Bluetooth adapters that don't require PC driver/firmware downloads.

| USB Bluetooth Adapter | Bluetooth Version | Status | Notes |
| :--- | :--- | :--- | :--- |
| **CSR8510 A10** | Bluetooth 4.0 | **Working** | Tested and verified (controllers + audio) |
| **UGREEN Bluetooth 6.0** | Bluetooth 6.0 | **Not Working** | Reported by community — investigating |

*Tip: If you use **ABadAvatar** and your Bluetooth adapter was already plugged in before turning on the console, unplug it and plug it back in once after BT360 starts. This keeps your Xbox 360 Wi-Fi working at the same time.*

Tested a different Bluetooth adapter? Open an [Issue](https://github.com/Tupapa2712/bt360/issues) with the adapter name and model (and attach `Hdd1:\bt360.log` if you can) so we can add it to this table!

### Controllers — Help Us Test More!
BT360 supports **Bluetooth controllers**, **wired USB controllers**, and **2.4 GHz USB dongle controllers**:

| Controller | Connection | Status |
| :--- | :--- | :--- |
| **Original PS3 (DualShock 3)** | Bluetooth & USB Cable | **Tested & Working** *(plug/unplug freeze fixed!)* |
| **PlayStation 4 (DualShock 4)** | Bluetooth & USB Cable | **Detected & Working** *(beta)* |
| **Generic Bluetooth Controllers (e.g. Ipega)** | Bluetooth | **Detected & Working** *(beta)* |
| **GameSir Controllers** | USB Cable & 2.4 GHz Dongle | **Tested & Working** |
| **Xbox One / Xbox Series X\|S** | Bluetooth / USB | *Not tested yet — please try and report!* |
| **PlayStation 5 (DualSense)** | Bluetooth / USB | *Not tested yet — please try and report!* |
| **Nintendo Switch Pro / Joy-Con** | Bluetooth / USB | *Not tested yet — please try and report!* |
| **Other Bluetooth / USB Controllers** | Bluetooth / USB | *Not tested yet — please try and report!* |

If you try BT360 with **Xbox One**, **Xbox Series X|S**, **PS5**, **PS4**, **Nintendo Switch**, or any other controller or Bluetooth dongle, please share how it went in [Issues](https://github.com/Tupapa2712/bt360/issues)!

---

## Transparency & Checksums

- **Full Source Code Included:** All source code for both `bt360.xex` and `bt360_manager.xex` is published openly here for complete transparency.
- **SHA-256 Checksums:** Every release includes a `SHA256SUMS.txt` file (and hashes in the release notes) so you can verify your downloads.

---

## Credits

Special thanks to the open-source projects and community work that made BT360 possible:

- **[BlueKitchen BTstack](https://github.com/bluekitchen/btstack)** — Bluetooth stack
- **Bluedroid SBC** — Bluetooth audio codec
- **[InvoxiPlayGames — UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch)** — Xbox 360 USB patch research
- **[EinTim23 — hiddriver360](https://github.com/EinTim23/hiddriver360)** & the Xbox 360 Homebrew Community — Controller driver and console research
- **Google Gemini AI** — Most of the code in this project was written with the assistance of Google Gemini.

---

## Disclaimer

**Use at your own risk.** The creator is **not responsible** for bricked consoles, data loss, or any damage to your console or accessories. BT360 was tested only on the creator's own Xbox 360 Slim.

---

## Support the Project

If BT360 is useful to you and you'd like to support future updates, you can buy me a coffee on Ko-fi:

[![Support on Ko-fi](https://img.shields.io/badge/Support%20on-Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/tupapa2712)
