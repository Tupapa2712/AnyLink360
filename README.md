# AnyLink 360

**Use Bluetooth headphones, USB headsets, and PlayStation, Xbox, Wii, GameSir, 8BitDo, or PC controllers on your Xbox 360!**

AnyLink 360 is an easy-to-use plugin and app for modded Xbox 360 consoles (**RGH / JTAG** and **ABadAvatar + XeUnshackle**). Plug in a regular USB Bluetooth adapter (or connect by USB cable) and enjoy wireless audio and modern controllers in your dashboard, Aurora, and games.

---

## ✨ What Can AnyLink 360 Do?

- **Play as Player 1 Without an Xbox 360 Controller:** Connect a PS3, PS4, PS5, Xbox One/Series, GameSir, 8BitDo, or PC controller and use it right away as Player 1 (up to 4 players at once) — no original Xbox 360 controller needed (sometimes).
- **Bluetooth Audio & USB Audio:** Listen to game audio through Bluetooth headphones, earbuds, or speakers, or plug in a USB headset/DAC. If you unplug your USB headset, audio automatically switches back to Bluetooth.
- **Vibration (Rumble) Support:** Supported wired and Bluetooth controllers vibrate naturally in games and in the built-in tester.
- **Automatic Reconnection:** Once you pair a Bluetooth controller or headset, AnyLink remembers it (up to 16 saved devices) and reconnects automatically when you turn it on.
- **Automatic Startup Detection (RGH / JTAG):** On RGH / JTAG consoles, leave your USB Bluetooth adapter plugged in and it is detected automatically when you power on the console.
  - **Important Note for ABadAvatar + XeUnshackle:** Because of how the ABadAvatar exploit boots, automatic Bluetooth dongle detection at startup is **not possible yet**. Once your Xbox 360 finishes starting up, simply **unplug and plug the Bluetooth dongle back in** so the console detects it right away.
- **Easy App Included (AnyLink 360 Manager):**
  - Pair and manage Bluetooth headphones & controllers.
  - Test every button, analog stick, and vibration with a live on-screen controller diagram.
  - Remap any button or trigger with a step-by-step guided wizard.
  - Switch between **5 languages** (English by default, Spanish, Portuguese, French, and Russian) and **5 color themes**.
  - Quick on-screen status bar shows **GREEN** when the plugin is active and **RED** if it is not installed yet.
  - Includes cover art, background, icon, and banner so it looks great automatically in Aurora.
- **Quick In-Game Menu:** Hold **`LB + RB + BACK`** for 1 second inside games or Aurora to quickly switch audio output or test vibration.
- **Safe & Stable (All Major Stability Issues Fixed):** Never modifies your console's internal system memory (NAND). All previous issues with **console crashes, red lights, Error E71, data corruption, Wi-Fi lockups, and USB port/drive lockups** have been **completely fixed** — tested and verified on an **Xbox 360 Slim E (Winchester motherboard)** as well as RGH consoles.

> **About Simultaneous Bluetooth Devices:** With the standard USB Bluetooth adapter used during testing, you can connect up to **2 Bluetooth devices at the same time** (for example, 1 headset + 1 controller, or 2 controllers). This limit comes from that specific adapter — using a better Bluetooth adapter may let you connect **more devices at the same time**.

---

## 🖼️ Screenshots

Real captures of **AnyLink 360 Manager** from the GitHub release **`anylink-v1.0`**, with the plugin loaded in Xenia (2560×1440):

### Main Menu
![AnyLink 360 Manager main menu](docs/screenshots/01-hub.png)

### Bluetooth
![Bluetooth device scan and management](docs/screenshots/02-bluetooth.png)

### Bluetooth Audio
![Bluetooth audio output, microphone and volume controls](docs/screenshots/03-bluetooth-audio.png)

### USB Audio
![USB audio device, channels and routing](docs/screenshots/04-usb-audio.png)

### Controls & Peripherals
![Controllers, keyboard and mouse, battery and remap options](docs/screenshots/05-controls-peripherals.png)

### Controller Tester & Vibration
![Live gamepad tester with vibration](docs/screenshots/06-gamepad-tester.png)

### Button Remap
![Guided remap wizard and per-button remapping](docs/screenshots/07-remap-controls.png)

### Settings
![Language, theme and advanced mode settings](docs/screenshots/08-settings.png)

---

## 📦 Which File Should I Download?

AnyLink 360 comes in two plugin versions — just pick the one that matches your Xbox 360:

| Your Xbox 360 Setup | Plugin File to Download |
|---|---|
| **RGH / JTAG** | **`AnyLink360_RGH_JTAG.xex`** |
| **ABadAvatar + XeUnshackle** *(or BadUpdate)* | **`AnyLink360_XeUnshackle.xex`** |

You should also download **`AnyLink360_Manager_v1.0.zip`**, which contains the **AnyLink 360 Manager** app, sound effects, and Aurora cover/background artwork.

---

## 🚀 Easy Step-by-Step Installation

### Step 1 — Install the Plugin
1. Download the plugin file for your console (`AnyLink360_RGH_JTAG.xex` **or** `AnyLink360_XeUnshackle.xex`).
2. **Rename it** to **`AnyLink360.xex`**.
3. Copy `AnyLink360.xex` into your **`Plugins`** folder (for example: `Hdd1:\Plugins\AnyLink360.xex` on RGH/JTAG, or `Usb0:\Plugins\AnyLink360.xex` on ABadAvatar + XeUnshackle).
4. Enable it in **DashLaunch** (or open your `launch.ini` file and add it to a free plugin slot under `[Plugins]`):
   - **On RGH / JTAG:**
     ```ini
     plugin5 = Hdd:\Plugins\AnyLink360.xex
     ```
   - **On ABadAvatar + XeUnshackle (USB):**
     ```ini
     plugin2 = Usb:\Plugins\AnyLink360.xex
     ```
   *(Use any free slot number from `plugin1` to `plugin5` — do not overwrite your existing plugins.)*

### Step 2 — Install the Manager App & Aurora Artwork
1. Unzip **`AnyLink360_Manager_v1.0.zip`** on your PC.
2. Copy the **`Apps`** folder to the root of your Xbox 360 hard drive (`Hdd1:\`) or USB drive (`Usb0:\`).
   - Your Manager will be at: `Apps\AnyLink 360 Manager\default.xex`
3. *(Optional, for Aurora artwork)* Copy the **`Aurora`** folder from the zip into your drive root (or copy `GameData\FFFF3601_00000189\` into your `Aurora\Data\GameData\` folder) so Aurora automatically displays the cover, background, icon, and banner.

### Step 3 — Restart & Enjoy!
1. **Restart your Xbox 360** so the plugin loads.
2. Plug in your USB Bluetooth adapter (or connect a controller / USB headset by cable).
   - **ABadAvatar + XeUnshackle users:** Wait until your Xbox 360 finishes booting, then **unplug and plug your Bluetooth dongle back in** (hot-plug) so it is detected. Automatic startup detection is not possible yet on ABadAvatar due to how the exploit starts.
3. Open **AnyLink 360 Manager** from Aurora.
   - If the top bar is **GREEN**, everything is ready!
   - Go to **Bluetooth** → **Scan BT Devices** to pair your headphones or wireless controllers.

---

## 🎮 Compatible Controllers

| Controller | USB Cable | Bluetooth | Vibration | Home / Guide Button | Notes |
|---|:---:|:---:|:---:|:---:|---|
| **PlayStation 3 (DualShock 3 / Sixaxis)** | ✅ | ✅ | ✅ | ✅ | Plug in by USB cable once to link it to your Xbox 360; after that, just press the PS button to connect wirelessly. |
| **PlayStation 4 (DualShock 4 & clones)** | ✅ | ✅ | ✅ | ✅ | Works great by cable and Bluetooth with player lightbar colors. *(See Known Issues below for slight BT delay.)* |
| **PlayStation 5 (DualSense)** | ✅ | ✅ | ✅ | ✅ | Works by USB cable and Bluetooth with full vibration. |
| **Nintendo Switch Pro Controller** *(Not Compatible Yet)* | ❌ | ❌ | ❌ | ❌ | **Only incompatible controller right now** — unstable over Bluetooth and misaligned mapping over USB cable. |
| **Xbox One & Xbox Series X\|S** | ✅ | ✅ | ✅ | ✅ | Works by USB cable and Bluetooth. |
| **GameSir Controllers** *(Nova, T4, G4/G7, Cyclone, etc.)* | ✅ | ✅ | ✅ | ✅ | Works in Xbox/XInput, PS4, and Android/DirectInput modes *(do not use Switch Pro mode)*. |
| **8BitDo Controllers** *(Pro 2, Ultimate, SN30, etc.)* | ✅ | ✅ | ✅ | ✅ | Works in XInput, PS4, and DirectInput modes *(do not use Switch Pro mode)*. |
| **Original Xbox Controllers (USB Adapters)** | ✅ | — | ✅ | — | Classic Xbox controllers via USB adapter supported. |
| **Nintendo Wii Remote / Classic** | — | ✅ | ✅ | ✅ | Connects via Bluetooth with player LEDs and vibration. |
| **Generic PC / Android Controllers** *(XInput & DirectInput)* | ✅ | ✅ | ✅ (USB) | Optional | If any button feels out of place, use the Manager's **Guided Remap Wizard** to set it up in seconds. |
| **USB / Bluetooth Keyboard & Mouse** | ✅ | ✅ | — | Mapped | Optional feature you can turn on inside Controls settings. |

---

## 📡 Compatible Bluetooth Adapters & Audio Devices

Most standard USB Bluetooth adapters (Bluetooth 4.0 to 5.4+) work with AnyLink 360:

| Bluetooth Adapter / Audio Type | Compatibility | Notes |
|---|:---:|---|
| **CSR 4.0 USB Dongles (CSR8510 & generic CSR clones)** | ✅ Recommended | Tested and reliable for startup detection, headphones, and controllers. Supports up to **2 Bluetooth devices at once** on this dongle. |
| **Barrot Bluetooth 5.0 / 5.3 USB Dongles** | ✅ Supported | Plug-and-play support. |
| **Intel Bluetooth 4.0 – 5.2 Adapters** | ✅ Supported | Plug-and-play support. |
| **Generic Standard USB Bluetooth 4.0 – 5.4+ Dongles** | ✅ Supported | Works automatically with the universal Bluetooth driver. Better dongles may support more than 2 simultaneous devices. |
| **Realtek (TP-Link UB500 / RTL8761B) & Broadcom** | ⚠️ Depends on adapter | Some units work right away; others need chipset firmware files to initialize. |
| **Bluetooth Headphones, Earbuds & Speakers** | ✅ Supported | Clean stereo game audio plus voice/microphone mode. |
| **USB Headsets, Speakers & Audio Adapters (USB Audio)** | ✅ Supported | Plug in by USB for instant audio; unplugging automatically switches back to Bluetooth. |

---

## 🕹️ Helpful Shortcuts

- **Quick In-Game Menu:** Hold **`LB + RB + BACK`** for 3 second.
- **Controller Tester on manager:** Hold **`X`** to test vibration · Hold **`START + BACK`** (1s) to switch Player 1–4 · Hold **`B`** to go back.
- **Button Remap Wizard on manager:** Follow the on-screen prompts · Hold **`START + BACK`** (2s) to cancel anytime · Wait **8 seconds** to skip a button your controller doesn't have.

---

## ⚠️ Known Issues (AnyLink 1.0)

- **Third-Party Controller Not Responding at First (Only if it happens):** Occasionally, if the Xbox 360 does not respond to your third-party controller right away, connect an **original Xbox 360 controller** (wired or wireless) once so the console validates input. Once it responds, you can disconnect the original Xbox 360 controller and keep using your third-party controller (any brand) normally.
- **Nintendo Switch Pro Controller (Not Compatible Yet):** The Switch Pro Controller is currently the **only incompatible controller**, both over USB cable (misaligned mapping) and over Bluetooth (unstable connection). A fix is planned for a future update.
- **ABadAvatar + XeUnshackle Bluetooth Dongle Startup:** Automatic startup detection of the Bluetooth dongle is not possible yet on ABadAvatar due to how the exploit runs — unplug and plug the Bluetooth dongle back in once the console finishes booting.
- **PS4 Controller over Bluetooth:** You may notice a slight input delay when playing wirelessly over Bluetooth.

---

## ☕ Support the Project

AnyLink 360 is completely free and built for the console modding community. If this project helped you enjoy Bluetooth audio or modern controllers on your Xbox 360, consider supporting my work on **Ko-fi**!

Every donation helps me keep improving AnyLink 360 and bring projects like this to more consoles — including **PlayStation 3 (PS3)**, **Nintendo Wii U**, and the **Original Xbox**.

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/tupapa2712)

👉 **Donate here:** https://ko-fi.com/tupapa2712

---

## ⚠️ Disclaimer

Although AnyLink 360 has been thoroughly tested and verified on real hardware, **you install and use this software strictly at your own risk**. As the developer, **I am not responsible for any bricked, damaged, or malfunctioning consoles, or any data loss** resulting from its use.

