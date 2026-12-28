# Borrador para el issue #59 (NO PUBLICADO)

Publicar solo cuando exista un archivo que la gente pueda descargar. No cerrar el issue. **No hay causa demostrada.**

Interno, qué dice la evidencia: Trinity con ABadAvatar y XeUnshackle, RTL8153 (`0BDA:8153`) detrás de un hub. En el log de v5.3.0 hay
tres arranques: uno con el Ethernet apagado; otro con enlace a los 62,4 s, tráfico 0/0, paso de Aurora al Manager a los 64 s y log
cortado a los 65 s; y otro donde el adaptador no aparece y el Manager abre bien. Coincide en el tiempo con el cambio de título, pero
no prueba la causa. Mismo borrador para Content-Mark-2830 (Reddit, Trinity con BadAvatar), que no mandó log.

---

**English**

Thanks for the logs. **We have not found the cause, and we are not calling this fixed.** In your last log everything stops about 2.5 seconds after the network link comes up, just as the console goes from Aurora to the Manager. That is a clue, not proof.

What changed in v6.0: link changes and re-plugging are handled more carefully, USB retries are limited, a program that asks the adapter for data can no longer wait forever, and `manager_update_check=0` stops the Manager from using the network as it opens (it still does by default).

Please test v6.0 with `usb_eth_enabled=1` and `diag_verbose=1`:

1. Stay in Aurora for 5 minutes with the network connected, without opening the Manager.
2. Set `manager_update_check=0`, restart and open the Manager. Then set it back to `1`, restart and open it again.
3. Play or download something for an hour.
4. If you can, repeat with the adapter plugged directly into the console, without the hub.

Send `AnyLink360.log` and `manager.log`, and tell us at which step it hung. The new `[DIAG-RED]` line, every 60 seconds, has the traffic, the transfers in progress, lost frames, errors and how busy the network thread was. Please remove anything private from the logs.

**Español**

Gracias por los logs. **No hemos encontrado la causa y no lo damos por arreglado.** En tu último log todo se para unos 2,5 segundos después de que la red conecte, justo cuando la consola pasa de Aurora al Manager. Es una pista, no una prueba.

Qué cambió en la 6.0: los cambios de enlace y reconectar el adaptador se tratan con más cuidado, los reintentos USB tienen un límite, un programa que pide datos al adaptador ya no puede esperar para siempre, y con `manager_update_check=0` el Manager no usa la red al abrirse (por defecto sí lo hace).

Prueba la 6.0 con `usb_eth_enabled=1` y `diag_verbose=1`:

1. Quédate en Aurora 5 minutos con la red conectada, sin abrir el Manager.
2. Pon `manager_update_check=0`, reinicia y abre el Manager. Después vuelve a `1`, reinicia y ábrelo otra vez.
3. Juega o descarga algo durante una hora.
4. Si puedes, repite con el adaptador directo a la consola, sin el hub.

Manda `AnyLink360.log` y `manager.log`, y di en qué paso se colgó. La línea nueva `[DIAG-RED]`, cada 60 segundos, tiene el tráfico, las transferencias en marcha, las tramas perdidas, los errores y lo ocupado que estuvo el hilo de red. Quita de los logs cualquier dato privado.
