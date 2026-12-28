# Draft replies for the issues touched by v6.0 (local, not published)

Before sending any of these: v6.0.0 is not published, so the user needs a test build first. Nothing below
has been verified on a console, and no issue should be closed. Logs:
`Apps\AnyLink 360\AnyLink360.log` (copy it right after the problem) and, for the Manager,
`Apps\AnyLink 360 Manager\manager.log`.

## #33 / #48 — Realtek firmware not found
Thanks for the logs. The v6.0 test build searches more drive roots, writes one line listing every path it
tried, and the Manager now says which firmware file is missing instead of "ready".
Please test: boot with the firmware installed, then open the Manager's Bluetooth screen.
If it still fails, send `AnyLink360.log` (look for `[BT-FW-STORE]`) and your adapter's VID:PID.

## #35 — DS4 / ASUS BT500
PS is already sent as a held button and Options as Start, so those were not changed. For the XBGuard menu we
only added diagnostics.
Please test: short and 3-second PS press; Options in an original Xbox game; then set `diag_verbose=1`,
open XBGuard with D-pad down + R3, navigate for 10 s and close it.
Send `AnyLink360.log` with the `[XV-PROBE]` line.

## #46 — Xbox Series over BLE
v6.0 answers the controller's connection-parameter and ATT requests, saves the bond and keeps the link
alive while idle. We do not know yet whether this covers your case.
Please test: pair, leave it idle for 3 minutes, reboot and reconnect.
If it fails, send `AnyLink360.log` with the `[BLE]`, `[BLE-SMP]` and `[BLE-HOGP]` lines, including `reason=0x..`.

## #47 — ASUS BT500 stuck in INIT
Your v4.1 log shows the firmware was not found. Firmware search and messages have changed since.
Please test with the v6.0 build and send `AnyLink360.log` with the `[BT-FW-STORE]` lines.

## #53 — ShanWan 2563:0555
Thank you for the analysis and the patch. v6.0 includes it, credited to you, **off by default** because it affects
every USB device that fails its first attempt. Please set `usbd_cfglen_patch=1` in `config.ini`, restart and try the dongle.
Send `AnyLink360.log`; the line to look for is `[USBD] usbd_cfglen_patch`. If anything gets worse, set it back to 0.

## #55 — NexiGo NS32 (057E:2009) connect/disconnect loop
v6.0 fixes a timing error, stops the loop after 5 quick failures (30 s pause) and has an optional minimal init.
Please test: connect by cable with default settings for 1 minute; then set `hid_switch_minimal_init=1`,
reboot and try again. If anything gets worse, set it back to 0.
Send `AnyLink360.log` with the `[HID-USB]` lines from both runs, working or not.

## #59 — RTL8153 behind a hub
v6.0 limits USB retries and handles link changes and re-attach more carefully. **We have not proven that this
causes your hang.**
Please test with `usb_eth_enabled=1` and `diag_verbose=1`: (1) 5 minutes of network without opening the
Manager, (2) set `manager_update_check=0`, reboot, open the Manager, (3) set it back to 1 and open it again.
Newer draft: `docs/duet/issue59_borrador.md`.
Send `AnyLink360.log` (`[ENET-DIAG]`, `[ENET-STATS]`, `[DIAG-RED]`) and `manager.log`, saying at which step it hung.

## #60 — PowerA 20D6:576D vibration
Your descriptor was the key: it is identical to another pad whose vibration format is known. v6.0 uses that format.
**Not verified on a console yet.** Please try a game with vibration and tell us if both motors work. If not, send `AnyLink360.log`.

## #61 — Orbita OT-PCG19 (20BC:5500)
Nothing changed in how the receiver is claimed: your newest log does not show it at all.
Please boot without the receiver, plug it in after Aurora is up, wait 30 s, then open
Manager → Diagnostics → Y and generate the device report (repeat on another USB port).
Send `AnyLink360.log` and the `device_report_*.txt` files.

## #63 — Wii Remote / Nunchuk
v6.0 fixes the button and Nunchuk parsing and reads the stick calibration.
Please test every button, C, Z and the stick at rest and at the edges.
If something is wrong, send `AnyLink360.log` (line `[BT-HID] ... calibracion Nunchuk`). Deleting
`Apps\AnyLink 360\wii_calib.bin` discards the stored calibration.

## #64 — Does not work on Peer Pressure
v6.0 writes `pploader.ini` in the format and location pploader reads, and the Manager says why the plugin did
not load.
Please install again from the Manager or the Windows installer and reboot.
If it is listed but not loaded, send `manager.log` (lines `[PP]`) and your `pploader.ini`.

## #66 — On-screen keyboard crashes with the Guide quick panel
v6.0 only hooks Guide scenes, so the keyboard should be left alone.
Please test with `guide_quick_panel=1`: open the Aurora keyboard several times, then the Guide.
If it still crashes, set `guide_quick_panel=0` and send `AnyLink360.log` with `diag_verbose=1`.

## #67 / #68 — Console reboots or freezes
We have not found the cause and nothing here is claimed as a fix; this build adds diagnostics.
Please set `diag_verbose=1`, play until it happens, and copy the log of that session before doing anything
else. Then repeat with vibration at 0 % (Manager → Settings → Vibration).
Send `AnyLink360.log` (and `.old`), with the `[DIAG-TITLE]`, `[DIAG-MEM]` and `[DIAG-USB]` lines, and the controllers used.
Newer draft for #68: `docs/duet/issue68_borrador.md`.

## #38 / #40 — Flydigi Vader 4 Pro and Direwolf 4
In Xbox 360 mode the pad sends 32-byte reports and the console only accepted 20 bytes. v6.0 changes that in memory (17559 only),
following a fix tested by others in hiddriver360. **Not verified by us on a console.** Please test Xbox 360 mode by cable and with the
receiver, then DInput (vibration and battery) and Switch mode. For the C-Media adapter: leave it plugged in, restart, and wait one minute.
Send `AnyLink360.log` with the `[XINPUT]`, `[HID-USB]`, `[USB-COLD]` and `[USB-AUDIO]` lines.
