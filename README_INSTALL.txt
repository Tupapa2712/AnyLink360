======================================================================
AnyLink 360 v6.0 - Manual Install (English)
======================================================================

Version 6.0 has not yet been confirmed on a console. Keep a copy of your
files before installing or updating (see "Update from 5.3" in README.md).

For most people, AnyLink360_Installer.exe is the easiest way to install.
Run it on Windows, choose your console type, and under "Install files
source" choose "Local files included in this installer (offline)" to use
the files included in the .exe (no internet needed) or "Latest version
from GitHub" to download the newest version.

This file is for manual installation, including consoles with no internal
hard drive.

AnyLink360_Manager_v6.0.zip has everything, so no internet is needed: the
Manager, the plugins for every console type and the firmware. The easiest
way is to extract it (step 1), open the Manager on the console and choose
Install with LOCAL FILES (OFFLINE). The steps below do it by hand.

1. EXTRACT THE PACKAGE
   Extract AnyLink360_Manager_v6.0.zip to the root of the drive:
   - Hdd1:\ for an internal hard drive
   - Usb0:\ for a USB-only setup

   You should end up with:
   Hdd1:\Apps\AnyLink 360 Manager\default.xex
   Hdd1:\Apps\AnyLink 360 Manager\AnyLink360_RGH.xex (and the others)
   Hdd1:\Apps\AnyLink 360 Manager\aurora_assets\...
   Hdd1:\Apps\AnyLink 360\firmware\...
   Hdd1:\Apps\AnyLink 360\xw.presets
   Hdd1:\Apps\AnyLink 360\pads.db
   (Use Usb0:\ instead of Hdd1:\ when you have no internal hard drive.)

2. CHOOSE THE RIGHT PLUGIN FILE
   They are in Apps\AnyLink 360 Manager:
   - RGH / JTAG / RGH3: AnyLink360_RGH.xex
     (AnyLink360_RGH_JTAG.xex is the same build and also works.)
   - ABadAvatar + XeUnshackle: AnyLink360_XeUnshackle.xex
   - Peer Pressure + pploader (EXPERIMENTAL): AnyLink360_PeerPressure.xex

3. COPY THE PLUGIN
   For RGH/JTAG and XeUnshackle, rename the file to AnyLink360.xex and
   copy it to the root of the storage you will use:
   - Internal hard drive: Hdd1:\AnyLink360.xex
   - No internal hard drive / USB only: Usb0:\AnyLink360.xex

   For Peer Pressure, rename AnyLink360_PeerPressure.xex to
   AnyLink360.xex and copy it to:
   Hdd:\PeerPressure\AnyLink360.xex

   The name you put in pploader.ini (step 4) must match this file.

   A 360 Slim with no hard drive was tested with everything on Usb0:.
   The Windows installer also supports a console with no internal HDD:
   it selects Usb0:, shows an explicit warning, and asks you to confirm
   before copying. With an internal HDD, a fresh install defaults to Hdd1:.
   You can still use this manual method if you prefer.

4. ADD THE PLUGIN TO DASHLAUNCH OR PPLOADER
   For RGH/JTAG and XeUnshackle, open launch.ini and add AnyLink in a
   free place. Put it first if you can:
   plugin1 = Hdd:\AnyLink360.xex
   or, for a USB-only console:
   plugin1 = Usb:\AnyLink360.xex

   Remove any older controller, Bluetooth, or USB audio plugins.
   Once the Manager is installed, you can also turn any plugin off and
   on again in Settings > CONSOLE PLUGINS.
   On ABadAvatar + XeUnshackle, launch.ini must be saved on the
   exploit USB drive (Usb0:\launch.ini).

   For Peer Pressure, do NOT use launch.ini. Open pploader.ini
   (the USB root takes priority; otherwise the HDD root) and add
   AnyLink in a free place:
   PluginN = Hdd:\PeerPressure\AnyLink360.xex

   Peer Pressure + pploader is EXPERIMENTAL. Peer Pressure changes
   protected system areas of the console and can require special
   hardware to recover if something goes wrong. Peer Pressure does not
   officially support plugins loaded by DashLaunch, and loading AnyLink
   through pploader can make the console unstable or stop it from
   starting. You need Peer Pressure and pploader installed first.
   Use this version at your own risk. Keep a USB stick with a working
   pploader.ini file for recovery. Peer Pressure also needs a compatible
   internal hard drive. See README.md.

5. RESTART AND OPEN THE MANAGER
   Restart the Xbox, open Aurora, and start "AnyLink 360 Manager".
   A green banner at the top means the plugin is active.

   UPDATE FROM THE MANAGER
   Open Settings > UPDATE (GITHUB) > UPDATE EVERYTHING. It downloads what
   is missing or old (plugin, Manager, firmware and licenses), checks it and
   keeps a backup. Restart the Xbox afterwards. It needs a published 6.0
   release and an internet connection.

   FIRMWARE FROM THE MANAGER
   Open Settings > FIRMWARE (GITHUB) and press A. It downloads the
   firmware pack and writes it with streaming to
   Apps\AnyLink 360\firmware. Restart the Xbox afterwards. The Xbox
   Wireless Adapter firmware (02FE/02E6) is not included; the PC
   installer can download the official Microsoft firmware for that
   adapter when you check the Xbox Wireless Adapter option.

   Both buttons need an internet connection. If a download fails, the
   old files stay in place.

OPTIONAL: BLUETOOTH
   Bluetooth is only needed for Bluetooth controllers and audio devices.
   Plug in a supported USB Bluetooth adapter. CSR 4.0 adapters and
   TP-Link UB500 / UB500 Plus are supported. If the adapter is not found
   at startup, unplug it and plug it back in after the Xbox starts.

   The included firmware files help supported adapters,
   but it does not make every controller or wireless receiver compatible.
   See COMPATIBILITY.md in the release for details.

OPTIONAL: WI-FI (EXPERIMENTAL, NOT VERIFIED ON A CONSOLE)
   Wi-Fi is off by default. Turn it on in Manager > WI-FI. It needs a
   listed adapter and, for Realtek and MediaTek, the files in the
   firmware\wifi folder. With a local build, copy the whole firmware
   folder to Hdd1:\Apps\AnyLink 360\firmware\ (or Usb0:). AIC8800D80
   firmware (by AICSemi, redistribution license unclear) is included in
   the local package and is in that same firmware folder. The Wi-Fi
   password is saved unencrypted.
   Adapter list and details: COMPATIBILITY.md.

PS3 CONTROLLER OVER BLUETOOTH
   With the Bluetooth adapter connected, plug the PS3 controller into the
   Xbox with a USB cable once. Wait a few seconds, unplug it, and press
   the PS button. Use the same Bluetooth adapter you will play with.

KNOWN LIMITATIONS
   - Original Xbox (backwards compatible) games: a disconnect report with
     one pad is still open (issue #70).
   - 240p Dream (t240.xex): controllers may still not be detected while
     240p is active. Disable the 240p add-on for those games if needed.
   - Long-press RB to exit Aurora and long-press PS/Guide to turn off the
     console can be seen as a simple press. Use an original Xbox 360
     controller for those two system actions for now.
   - Some low-cost Bluetooth adapters need to be unplugged and plugged
     back in after the Xbox starts.

SAFE START AND GUIDE PANEL
   Hold LB + RB while the console starts to load AnyLink without drivers.
   In a game or dashboard, press the Guide button and choose AnyLink 360
   (where Windows Media Center was) to open the quick panel.
======================================================================
