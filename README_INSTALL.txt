========================================================================
AnyLink 360 v1.1 - Installation Guide (English)
========================================================================

1. CHOOSE YOUR PLUGIN BUILD (pick ONE):
   - RGH / JTAG consoles:
     Copy AnyLink360_RGH_JTAG.xex to Hdd1:\Plugins\AnyLink360.xex
     (Includes safe, reversible UsbdSecPatch for third-party controllers.)

   - ABadAvatar + XeUnshackle / BadUpdate consoles:
     Copy AnyLink360_XeUnshackle.xex to your Plugins folder as AnyLink360.xex
     (Uses XeUnshackle's built-in UsbdSecPatch without conflicts.)

   Register the plugin in your launch.ini under [Plugins]:
     plugin5 = Hdd:\Plugins\AnyLink360.xex   (or Usb:\Plugins\AnyLink360.xex)

2. INSTALL THE MANAGER APP & AURORA ASSETS:
   Extract AnyLink360_Manager_v1.1.zip to the root of your drive (Hdd1:\ or Usb0:\):
   - Apps\AnyLink 360 Manager\default.xex
   - Apps\AnyLink 360 Manager\Sounds\*.wav
   - Aurora\Data\GameData\FFFF3601_00000189\GCFFFF3601.asset (Cover)
   - Aurora\Data\GameData\FFFF3601_00000189\BKFFFF3601.asset (Background)
   - Aurora\Data\GameData\FFFF3601_00000189\GLFFFF3601.asset (Icon + Banner)

3. REBOOT AND LAUNCH:
   - Reboot the console so DashLaunch / XeUnshackle loads AnyLink360.xex.
   - Launch AnyLink 360 Manager from Aurora.
   - The top status banner turns GREEN when AnyLink360.xex is active.
   - Default language is English. Change language anytime in Settings (console
     notifications update immediately to the selected language).

4. CONTROLS & SHORTCUTS:
   - Quick Overlay (in-game / Aurora): Hold LB + RB + BACK (~1s)
   - Controller Tester: Hold X (Vibrate) | Hold START+BACK 1s (Switch P1-P4) | Hold B (Exit)
   - Remap Wizard: Follow prompts | Hold START+BACK 2s (Cancel) | Wait 8s (Skip step)

========================================================================
Title ID: FFFF3601 | Version: 1.1 | Retail XEX2 | Zero NAND Writes
========================================================================
