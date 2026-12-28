AnyLink 360 v6.0 - complete package (no internet needed)
========================================================

ENGLISH
Extract everything to the root of the console's drive: Hdd1: with a hard drive, Usb0: without one.
Keep the folders as they are. If the drive already has an "Apps" folder, merge them.
Back up launch.ini (or pploader.ini) first.

A) With the Manager (recommended)
1. On the console, open "AnyLink 360 Manager" (Apps\AnyLink 360 Manager\default.xex).
2. Choose Install and keep LOCAL FILES (OFFLINE) as the source.
3. Pick your console type and the drive, install, and restart.

B) By hand
1. In "Apps\AnyLink 360 Manager", take the plugin for your console:
     RGH / JTAG:                AnyLink360_RGH.xex
     ABadAvatar + XeUnshackle:  AnyLink360_XeUnshackle.xex
     Peer Pressure:             AnyLink360_PeerPressure.xex
2. Copy it to the root of the same drive with the name AnyLink360.xex.
   Peer Pressure: copy it to Hdd1:\PeerPressure\ instead.
3. Add it to a free plugin line:
     launch.ini:                plugin1 = Hdd:\AnyLink360.xex
     pploader.ini:              Plugin1 = Hdd:\PeerPressure\AnyLink360.xex
   On a USB drive, write Usb: instead of Hdd:.
   With XeUnshackle, use the launch.ini of the exploit USB stick.
4. Restart. The firmware is already in place.

If the console does not start well, remove the AnyLink360 line from that file on a PC.

ESPANOL
Extrae todo en la raiz de la unidad de la consola: Hdd1: con disco duro, Usb0: sin el.
No cambies las carpetas. Si la unidad ya tiene una carpeta "Apps", combinalas.
Antes, guarda una copia de launch.ini (o pploader.ini).

A) Con el Manager (recomendado)
1. En la consola, abre "AnyLink 360 Manager" (Apps\AnyLink 360 Manager\default.xex).
2. Elige Instalar y deja ARCHIVOS LOCALES (SIN INTERNET) como origen.
3. Elige el tipo de consola y la unidad, instala y reinicia.

B) A mano
1. En "Apps\AnyLink 360 Manager", busca el plugin de tu consola:
     RGH / JTAG:                AnyLink360_RGH.xex
     ABadAvatar + XeUnshackle:  AnyLink360_XeUnshackle.xex
     Peer Pressure:             AnyLink360_PeerPressure.xex
2. Copialo a la raiz de la misma unidad con el nombre AnyLink360.xex.
   Peer Pressure: copialo a Hdd1:\PeerPressure\.
3. Ponlo en una linea de plugin libre:
     launch.ini:                plugin1 = Hdd:\AnyLink360.xex
     pploader.ini:              Plugin1 = Hdd:\PeerPressure\AnyLink360.xex
   En una unidad USB, escribe Usb: en vez de Hdd:.
   Con XeUnshackle, usa el launch.ini del USB del exploit.
4. Reinicia. El firmware ya esta en su sitio.

Si la consola no arranca bien, quita la linea de AnyLink360 de ese archivo desde un PC.

Source code / Codigo fuente: https://github.com/Tupapa2712/AnyLink360
