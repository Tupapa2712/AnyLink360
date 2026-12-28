# Revisión de los adaptadores USB (28/12/2026)

Se buscó en cada driver lo que fallaba en el AIC8800D80: configuración USB repetida, firmware elegido sin mirar la
revisión del chip y archivos que faltan. Referencia: Linux (solo hechos). **Los cambios de esta revisión no están
probados en consola**; el arreglo del AIC8800D80, sí. Todo va en código común a las tres variantes del plugin.

| Módulo | Resultado | Cambio |
|---|---|---|
| Bluetooth USB (todas las marcas) | Repetía SET_CONFIGURATION al conectar, salvo el AIC8800 | Se empieza leyendo el descriptor. Se mantiene solo al tomar en frío un nodo antiguo sin Wi-Fi abierto; si el chip la rechaza (STALL), se sigue. La recuperación 0→1 no cambia |
| Wi-Fi Realtek y MediaTek (`wifi_usb_port.cpp`) | La repetía si el chip no contestaba a GET_CONFIGURATION | Al abrir, solo si el chip dice que no tiene ninguna. A ciegas, solo al reintentar y nunca en un combo |
| Wi-Fi y Bluetooth AIC8800D80 | Ya corregido | Ninguno |
| Ethernet USB | Solo cambia de configuración a propósito (CDC a la del fabricante). No usa archivos de firmware | Ninguno |
| Firmware Broadcom | Se elegía por VID:PID | Primero, el del chip que contesta (LMP subversion); después, los nombres de antes |
| Firmware Intel | El `.ddc` no se cargaba en las variantes 11h a 14h. Faltaban 5 `.bseq` de otras revisiones del 7260 y el 7265 | El `.ddc` sale del `.sfi` cargado. Añadidos los 5 archivos, de linux-firmware |
| Firmware Realtek y MediaTek (Bluetooth y Wi-Fi) | Ya se elige por el chip | Ninguno |

## Límites

- **Intel 8260 y posteriores:** en modo de arranque, el chip quiere el firmware (0xFC09) por bulk y avisa del
  arranque con un evento propio. AnyLink lo manda por el endpoint 0, así que no se espera que arranquen. El AX210
  y los siguientes usan además otro formato de versión. El README ya los da como no compatibles.
- **MT6639 (MT7927) Bluetooth:** `BT_RAM_CODE_MT6639_2_1_hdr.bin` no está en el `WHENCE` de linux-firmware; no se incluye.
- **Broadcom:** solo hay tres `.hcd`; las demás marcas siguen con la ROM del chip.
- **AIC8800:** solo hay firmware para el D80. **RTL8153C, RTL8156 y RTL8152:** se rechazan sin tocarlos.

Pruebas: `TestByRevision` en `tests/host/test_bt_loaders.cpp`. El orden de las peticiones USB de Bluetooth y Wi-Fi no
tiene prueba en PC: solo se puede comprobar en la consola.
