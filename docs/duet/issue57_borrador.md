# Borrador para el issue #57 (NO PUBLICADO)

Publicar solo cuando exista un archivo que la gente pueda descargar. Hoy no lo hay.

---

**English**

Update: USB Wi-Fi support has been written for AnyLink 360 v6.0, but **it has not been run on a console yet**, so please do not buy an adapter for it.

It is off by default and has drivers for Realtek RTL8811CU/8821CU, RTL8812BU/8822BU, RTL8822CU, RTL8812AU, RTL8811AU/8821AU, MediaTek MT7921AU, MT7612U/MT7632U and AIC8800D80 (WPA2 and, except on AIC8800, WPA3). Nothing else is supported. The exact USB IDs are in COMPATIBILITY.md.

New since the last draft: the Manager has a Wi-Fi assistant, both the Bluetooth and the Wi-Fi of the adapters that have the two are used, and there is an experimental option to use an Android phone's internet over USB (`usb_tether=1`, off by default). None of this has been run on a console either.

If you have one of these and can test: turn Wi-Fi on in Manager → WI-FI, restart, connect to your network and use it for 10 minutes. Then send the adapter's USB ID, your router's security type (WPA2 or WPA3) and `AnyLink360.log`, taken with `diag_verbose=1`. Remove anything private from the log before posting it.

**Español**

Novedad: el Wi-Fi USB ya está escrito para AnyLink 360 v6.0, pero **todavía no se ha probado en ninguna consola**, así que no compres un adaptador por esto.

Viene apagado y tiene driver para Realtek RTL8811CU/8821CU, RTL8812BU/8822BU, RTL8822CU, RTL8812AU, RTL8811AU/8821AU, MediaTek MT7921AU, MT7612U/MT7632U y AIC8800D80 (WPA2 y, salvo en el AIC8800, WPA3). Nada más. Los ID USB exactos están en COMPATIBILITY.md.

Nuevo desde el borrador anterior: el Manager tiene un asistente de Wi-Fi, en los adaptadores con Bluetooth y Wi-Fi se usan los dos, y hay una opción experimental para usar por USB el internet de un móvil Android (`usb_tether=1`, apagada por defecto). Tampoco se ha probado en ninguna consola.

Si tienes uno de estos y puedes probar: activa el Wi-Fi en Manager → WI-FI, reinicia, conéctate a tu red y úsala 10 minutos. Después manda el ID USB del adaptador, la seguridad de tu router (WPA2 o WPA3) y `AnyLink360.log`, sacado con `diag_verbose=1`. Quita del log cualquier dato privado antes de publicarlo.
