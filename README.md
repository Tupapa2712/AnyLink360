# AnyLink 360

**Edit:** Please note that **ABadAvatar** and **XeUnshackle** are currently **not compatible with Bluetooth audio** (USB audio and controller support work without any issues on both, though).
**Testing:** All tests were performed only on consoles running RGH and ABadAvatar + XeUnshackle.
**Stealth server compatibility:** Compatible with stealth servers when only one Bluetooth device is connected at a time; personally tested with XBGuard on RGH.
**Use USB audio and modern controllers on both RGH and ABadAvatar + XeUnshackle, plus Bluetooth audio on RGH!**

AnyLink 360 is an easy-to-use plugin and app for modded Xbox 360 consoles (**RGH** and **ABadAvatar + XeUnshackle**). Plug in a regular USB Bluetooth adapter (or connect by USB cable) and enjoy wireless audio and modern controllers in your dashboard, Aurora, and games.

---

## ✨ What Can AnyLink 360 Do?

- **Play as Player 1 Without an Xbox 360 Controller:** Connect a PS3, PS4, PS5, Xbox One/Series, GameSir, 8BitDo, or PC controller and use it right away as Player 1 (up to 4 players at once) — no original Xbox 360 controller needed (sometimes).
- **Bluetooth Audio & USB Audio:** Bluetooth audio is supported on RGH. USB audio and controller support work on both RGH and ABadAvatar + XeUnshackle.
- **Vibration (Rumble) Support:** Supported wired and Bluetooth controllers vibrate naturally in games and in the built-in tester.
- **Automatic Reconnection:** Once you pair a Bluetooth controller or headset, AnyLink remembers it (up to 16 saved devices) and reconnects automatically when you turn it on.
- **Automatic Startup Detection (RGH and ABadAvatar + XeUnshackle):** Leave your USB Bluetooth adapter plugged in; it is detected automatically when you power on the console.
- **Easy App Included (AnyLink 360 Manager):**
  - Pair and manage Bluetooth headphones & controllers.
  - Test every button, analog stick, and vibration with a live on-screen controller diagram.
  - Remap any button or trigger with a step-by-step guided wizard.
  - Switch between **5 languages** (English by default, Spanish, Portuguese, French, and Russian) and **5 color themes**.
  - Quick on-screen status bar shows **GREEN** when the plugin is active and **RED** if it is not installed yet.
  - Includes cover art, background, icon, and banner so it looks great automatically in Aurora.
- **Quick In-Game Menu:** Hold **`LB + RB + BACK`** for 1 second inside games or Aurora to quickly switch audio output or test vibration.
- **Tested on RGH and ABadAvatar + XeUnshackle:** Tests were performed only on consoles running these two setups, including an Xbox 360 Slim E (Winchester motherboard).

> **About Simultaneous Bluetooth Devices:** With the standard USB Bluetooth adapter used during testing, you can connect up to **2 Bluetooth devices at the same time** (for example, 1 headset + 1 controller, or 2 controllers). This limit comes from that specific adapter — using a better Bluetooth adapter may let you connect **more devices at the same time**.

---

## 🖼️ Screenshots

### Main Menu
![AnyLink 360 Manager main menu](docs/screenshots/01-hub.png)

---

## 📦 Which File Should I Download?

AnyLink 360 comes in two plugin versions — just pick the one that matches your Xbox 360:

| Your Xbox 360 Setup | Plugin File to Download |
|---|---|
| **RGH** | **`AnyLink360_RGH.xex`** |
| **ABadAvatar + XeUnshackle** *(or BadUpdate)* | **`AnyLink360_XeUnshackle.xex`** |

You should also download **`AnyLink360_Manager_v1.0.zip`**, which contains the **AnyLink 360 Manager** app, sound effects, and Aurora cover/background artwork.

---

## 🚀 Easy Step-by-Step Installation

### Step 1 — Install the Plugin
1. Download the plugin file for your console (`AnyLink360_RGH.xex` **or** `AnyLink360_XeUnshackle.xex`).
2. **Rename it** to **`AnyLink360.xex`**.
3. Copy `AnyLink360.xex` into your **`Plugins`** folder (for example: `Hdd1:\Plugins\AnyLink360.xex` on RGH, or `Usb0:\Plugins\AnyLink360.xex` on ABadAvatar + XeUnshackle).
4. Enable it in **DashLaunch** (or open your `launch.ini` file and add it to a free plugin slot under `[Plugins]`):
   - **On RGH:**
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
| **CSR 4.0 USB Dongles (CSR8510 & generic CSR clones)** | ✅ Recommended | Tested on RGH and ABadAvatar + XeUnshackle for startup detection and controller support. Bluetooth audio is supported on RGH. |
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
- **Bluetooth Dongle Not Detected:** If the dongle is not detected in a particular case, unplug it and plug it back in with the console already powered on.
- **PS4 Controller over Bluetooth:** You may notice a slight input delay when playing wirelessly over Bluetooth.

---

## ☕ Support the Project

AnyLink 360 is completely free and built for the console modding community. If this project helped you enjoy Bluetooth audio or modern controllers on your Xbox 360, consider supporting my work on **Ko-fi**!

Every donation helps me keep improving AnyLink 360 and bring projects like this to more consoles — including **PlayStation 3 (PS3)**, **Nintendo Wii U**, and the **Original Xbox**.

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/tupapa2712)

👉 **Donate here:** https://ko-fi.com/tupapa2712

---


## 🙏 Credits and thanks

**Used in AnyLink:**

- [InvoxiPlayGames — UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch): USB security patch used by AnyLink to enable custom USB peripherals on Xbox 360.

**Bundled third-party dependency:**

- [Sean Barrett — stb_image](https://github.com/nothings/stb): image-loading library included in the AnyLink Manager (MIT or public-domain license).

**Thanks and acknowledgments:**

Special thanks to these creators for their research, development, shared findings, and support for the original BT360 fork I created:

- [sebastian09781 — Blue360](https://github.com/sebastian09781/Blue360): thank you for your work on Bluetooth and USB controller/audio support for Xbox 360 and for your community support.
- [TommyNps — bt360-main_clone_fix-1.0](https://github.com/TommyNps/bt360-main_clone_fix-1.0): thank you for your development, research, and support around the original BT360 project and Xbox 360 Bluetooth.
- [EinTim23 — HidDriver360](https://github.com/EinTim23/hiddriver360): thank you for your research and work on Xbox 360 HID drivers.

---

## ⚠️ Disclaimer

Although AnyLink 360 has been thoroughly tested and verified on real hardware, **you install and use this software strictly at your own risk**. As the developer, **I am not responsible for any bricked, damaged, or malfunctioning consoles, or any data loss** resulting from its use.

