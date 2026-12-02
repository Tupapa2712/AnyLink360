# BT360 — Bluetooth Controllers, USB HID & A2DP Audio System Plugin for Xbox 360

**BT360** is a resident Xbox 360 system plugin (`bt360.xex`, base `0x81E60000`, 100% static memory, zero CRT in `DISPATCH_LEVEL`) paired with a modern **Xbox 360 Blades / XBLA** D3D9 companion app (`bt360_manager.xex`).

It adds native **Bluetooth Classic HID**, **Bluetooth Low Energy (BLE HOGP)**, **Wired USB HID + UsbdSecPatch**, **persistent per-controller button remapping**, and **low-latency Bluetooth A2DP SBC system/game audio** to RGH/JTAG Xbox 360 consoles (tested on retail kernel `2.0.17559.0`).

---

## Features

- **Multi-Controller Bluetooth & USB Coexistence (up to 4 XInput ports):**
  - **Bluetooth Classic HID:** DualShock 3 (with USB auto-pairing of host MAC), DualShock 4 (with USB Link Key pairing), DualSense, Nintendo Switch Pro, and Generic HID gamepads.
  - **Bluetooth LE (HOGP):** Xbox One S / Xbox Series X\|S wireless controllers.
  - **Wired USB HID + Integrated `UsbdSecPatch`:** PlayStation/Nintendo USB HID controllers + native 3rd-party XInput USB controllers/receivers (e.g., GameSir 2.4 GHz receivers) with hot-plug support and rumble.
- **Bluetooth Audio (A2DP Source + SBC + Xbox 360 Kernel MEC):**
  - Captures 48 kHz 5.1 system & game audio via Xbox 360 kernel MEC (`XAudioRegisterRenderDriverMECClient` / `XAudioCaptureRenderDriverFrame`) and streams Joint Stereo SBC to Bluetooth headphones and speakers.
  - Low-latency ring buffer (`~21 ms` pre-buffer, `drop-oldest` ceiling) with TX priority for HID over A2DP Media and ACL backpressure so audio never starves gamepads.
  - **Global In-Game Volume Hotkeys:** `LB + RB + D-Pad Up / Down` (volume) and `LB + RB + D-Pad Left / Right` (mute) anywhere in Aurora or games.
- **Autonomous Auto-Reconnect & Persistent Storage:**
  - Saves paired controllers and audio devices in `/Hdd1/bt360_paired.bin` and BTstack link/LE keys in `/Hdd1/bt360_keys.bin`.
  - Automatically reconnects paired controllers and headphones/speakers in Aurora and in-game without opening `BT360 Manager`.
- **Persistent Controller Remapping (`/Hdd1/bt360_maps.bin`):**
  - 17-input remap including the **Xbox Guide button**, deadzone (`0–30%`), stick swap, axis inversion, 3 quick presets, live visual controller tester, and rumble test.
- **Modern Xbox 360 Blades / XBLA UI (`bt360_manager.xex`):**
  - Vertical animated Blades sidebar, anti-aliased Spanish UI, 4:3 SDTV (`480i/480p`) and 16:9 HDTV (`720p/1080p`) support.

---

## Compatible Bluetooth USB Dongles

BT360 dynamically detects **any standard USB Bluetooth HCI dongle** exposing USB Wireless Controller class `0xE0 / 0x01 / 0x01` and opens its Interrupt IN, Bulk IN, and Bulk OUT endpoints automatically.

- **Works out-of-the-box:** Standard HCI dongles with built-in ROM/flash firmware (no host OS firmware download required), including **CSR8510 A10 Bluetooth 4.0** (verified reference hardware, `VID 0x0A12 / PID 0x0001`), **Barrot**, **ATS2851**, and generic Bluetooth 2.0 / 4.0 / 5.0 / 5.3 HCI dongles with onboard firmware.
- **Not supported (yet):** Dongles that require the host OS to upload a proprietary `.bin`/`.hcd` firmware patch on every boot (e.g., some **Broadcom BCM20702**, **Intel**, or flashless **Realtek RTL8761B** adapters).

---

## Installation (RGH / JTAG)

1. Copy `bt360.xex` to `Hdd1:\bt360.xex`.
2. Add `bt360.xex` as a plugin in `Hdd1:\launch.ini` (for example, `plugin4 = Hdd1:\bt360.xex`).
3. Copy `bt360_manager.xex` to `Hdd1:\Content\0000000000000000\BT360 Manager\default.xex` (or your preferred Aurora homebrew folder).
4. Plug in your Bluetooth USB dongle and reboot the Xbox 360.

---

## Building from Source

Requires the **Xbox 360 XDK** (`2.0.21256.0`) and Visual Studio 2010 toolchain:

```bat
build.bat
cd manager
build_manager.bat
```

- `build\bt360.xex` — System DLL plugin (`0x81E60000`, `0xA0000` image size, `/W4 /WX`, 0 CRT in `DISPATCH_LEVEL`).
- `build\bt360_manager.xex` — Aurora D3D9 Blades Manager app (Title ID `0x42543336`).

---

## Credits & Third-Party Libraries

- [BlueKitchen BTstack](https://github.com/bluekitchen/btstack) (static zero-malloc port for Xbox 360 kernel USBD).
- Bluedroid SBC encoder (bundled via BTstack).
- `UsbdSecPatch` concept by InvoxiPlayGames.
