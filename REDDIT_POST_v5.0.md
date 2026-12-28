# AnyLink 360 v5.0.0

**EN:** AnyLink 360 v5.0.0 is out! Almost any controller, headset, keyboard, or mouse on Xbox 360 (RGH / JTAG / RGH3, ABadAvatar + XeUnshackle, Peer Pressure + pploader experimental). Bluetooth is optional.

**ES:** ¡AnyLink 360 v5.0.0 ya está disponible! Casi cualquier mando, auricular, teclado o ratón en Xbox 360 (RGH / JTAG / RGH3, ABadAvatar + XeUnshackle, Peer Pressure + pploader experimental). El Bluetooth es opcional.

🔗 Repository / Repositorio: https://github.com/Tupapa2712/AnyLink360
⬇️ Download v5.0.0 / Descargar v5.0.0: https://github.com/Tupapa2712/AnyLink360/releases/tag/v5.0.0

## What's new / Novedades

- **One self-contained Windows installer** (no .NET needed). Updates in place on the same drive/folder, keeps your settings, copies all 60 firmware files, cleans old legacy firmware leftovers, and never deletes `xone_dongle_02fe.bin`, `xone_dongle_02e6.bin`, or files named in `dongle.ini`.
  **Instalador de Windows autocontenido** (sin .NET). Actualiza en el mismo lugar, conserva tus ajustes, copia los 60 firmwares, limpia restos antiguos y nunca borra `xone_dongle_02fe.bin`, `xone_dongle_02e6.bin` ni archivos referenciados en `dongle.ini`.
- **Fresh install = Hdd1 if an internal HDD exists. No HDD = Usb0 with an explicit warning and confirmation.**
  **Instalación nueva = Hdd1 si hay disco interno. Sin disco = Usb0 con aviso explícito y confirmación.**
- **Never forces `plugin1`:** reuses the AnyLink slot or the first free slot and keeps Stealth/xbdm and other plugins in place. Known conflicts (`UsbdSecPatch.xex`, `hiddriver.xex`, `BT360.xex`, AmpJack `xw`/`xa`) can be removed with a clear warning.
  **Nunca fuerza `plugin1`:** reutiliza el slot de AnyLink o el primer slot libre y mantiene Stealth/xbdm y otros plugins. Los conflictos conocidos se pueden quitar con un aviso claro.
- **Dynamic paths:** plugin, Manager, settings, firmware, logs, and updates work from the active drive (`Hdd1:`, `Usb0:`–`Usb3:`, `IntMu:`) without forcing `Hdd1:`.
  **Rutas dinámicas:** plugin, Manager, ajustes, firmware, logs y actualizaciones funcionan desde la unidad activa sin forzar `Hdd1:`.
- **Canonical firmware first:** 60-file pack (about 9.16 MB), streamed by the v5.0 Manager. Old `bt_<vid>_<pid>_fw.bin` files are only fallbacks or explicit `dongle.ini` overrides.
  **Firmware canónico primero:** pack de 60 archivos (~9.16 MB) con streaming en el Manager v5.0. Los archivos antiguos `bt_<vid>_<pid>_fw.bin` solo son respaldo o override explícito en `dongle.ini`.
- **Optional USB Ethernet** (NetUsb360/CUsbEnet, kernel 17559, off by default, GPL-2.0 credits included).
  **USB Ethernet opcional** (NetUsb360/CUsbEnet, kernel 17559, apagado por defecto, créditos GPL-2.0 incluidos).
- **Bluetooth and controller fixes:** more reliable reconnect, TP-Link UB500/UB500 Plus/UB600, Flydigi Vader 4 Pro/Direwolf, Razer Wolverine V2, original Xbox games with vibration.
  **Mejoras de Bluetooth y mandos:** reconexión más fiable, TP-Link UB500/UB500 Plus/UB600, Flydigi Vader 4 Pro/Direwolf, Razer Wolverine V2, juegos de Xbox original con vibración.

## Update from v4.1 / Actualizar desde v4.1

1. Open **Settings → ACTUALIZAR (GITHUB)** in the old Manager. It updates plugin + Manager to v5.0.0, then reboot/relaunch.
2. Open the new v5.0 Manager and press **Settings → FIRMWARE (GITHUB)** (or run it again if you want the 60-file firmware pack, about 9.16 MB, installed with streaming).

1. Abre **Settings → ACTUALIZAR (GITHUB)** en el Manager antiguo. Actualiza plugin + Manager a v5.0.0 y luego reinicia/relanza.
2. Abre el nuevo Manager v5.0 y pulsa **Settings → FIRMWARE (GITHUB)** (o repítelo si quieres instalar el pack de 60 firmwares, ~9.16 MB, con streaming).

**Keep plugin and Manager on the same drive and from the same version. Remove other controller/Bluetooth/USB audio plugins first. For Peer Pressure do not edit `launch.ini`; for ABadAvatar + XeUnshackle keep `launch.ini` on `Usb0:`.**

**Mantén plugin y Manager en la misma unidad y de la misma versión. Quita antes otros plugins de mandos/Bluetooth/audio USB. En Peer Pressure no edites `launch.ini`; en ABadAvatar + XeUnshackle mantén `launch.ini` en `Usb0:`.**

**Tested consoles / Consolas probadas:** RGH / JTAG / RGH3 (including Corona), ABadAvatar + XeUnshackle (including Winchester), Peer Pressure + pploader (experimental), Xbox 360 Slim with no internal HDD on Usb0.

⚠️ **Peer Pressure + pploader is experimental. Use at your own risk.** It modifies NAND/HDD security areas and may require special hardware to recover. The installer does not install Peer Pressure or pploader. **Use at your own risk / bajo tu propio riesgo.**

☕ If AnyLink 360 helped you / Si AnyLink 360 te ayudó: **https://ko-fi.com/tupapa2712**

**Credits / Créditos:** t240.xex / 240p Dream (Tupapa2712) · AmpJack (Roasted-Codes) · UsbdSecPatch (InvoxiPlayGames) · XInputCapsPatch (dispew) · hiddriver360 (EinTim23) · linux-firmware · Peer Pressure (grimdoomer) · pploader (proferabg) · XboxTLS (JakobRangel) · BearSSL · Blue360 (sebastian09781) · bt360 (TommyNps) · NetUsb360 (marcusisdahl) · CUsbEnet (proferabg, GPL-2.0). Thanks to everyone on Reddit and GitHub who tested and shared logs / Gracias a todos en Reddit y GitHub que probaron y compartieron logs.
