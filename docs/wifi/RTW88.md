# Realtek por USB (`src/wifi/rtw88/`)

Port de rtw88 sobre `wifi_hal` en modo softMAC (W6). **Sin verificar en consola: ningún adaptador real ha
hablado aún con este código.** Todo está detrás de `wifi=1`.

| Chip | También vendido como | Firmware | Tablas |
|---|---|---|---|
| RTL8821CU | RTL8811CU | `rtw8821c_fw.bin` | `rtw8821c_tables.bin` |
| RTL8822BU | RTL8812BU | `rtw8822b_fw.bin` | `rtw8822b_tables.bin` |
| RTL8822CU | RTL8812CU | `rtw8822c_fw.bin` | `rtw8822c_tables.bin` |
| RTL8812AU | | `rtw8812a_fw.bin` | `rtw8812a_tables.bin` |
| RTL8821AU | RTL8811AU | `rtw8821a_fw.bin` | `rtw8821a_tables.bin` |

El chip se elige por VID:PID (`wifi_device_db.h`). 13B1:0043 figura en dos chips: se lee el registro 0xFC.
Un VID:PID que no está en la tabla no se reclama.

## Origen y licencia

- Código: [lwfinger/rtw88](https://github.com/lwfinger/rtw88), commit
  `f1dd7c3a5b87478ab23c3dbb1f8f0d6b82f3f71c`. Los archivos portados admiten `GPL-2.0 OR BSD-3-Clause`; aquí se
  usan con BSD-3-Clause y conservan su copyright. Texto y autores: `third_party/licenses/BSD-3-Clause-rtw88.txt`.
- Propios (GPL-3.0-or-later): `rtw_compat.h`, `rtw_port.cpp`, `rtw_tables.*`, `rtw_wifi.*` y `rtw_wifi_usb.*`.
- Nada de mac80211: escaneo, asociación, WPA2 y tramas los pone `wifi_core`.
- Tablas del chip: `scripts/gen_rtw_tables.py` las convierte en `firmware/wifi/*_tables.bin`. En la imagen
  del plugin no caben (unos 680 KB).
- Firmware: linux-firmware (git.kernel.org), carpeta `rtw88`, commit
  `6569e83cfaab540272bc7ae4a28957a00e9f8d1a`, sin modificar. `WHENCE` lo pone bajo la licencia de Realtek, que
  permite redistribuirlo en binario: `third_party/licenses/firmware-Realtek.txt`.

| Archivo | Bytes | SHA-256 |
|---|---|---|
| `rtw8821c_fw.bin` | 139472 | `2ef409bc418549fcf294061dd0cae1fc22fd9da79b60524950b25de18732f3f0` |
| `rtw8822b_fw.bin` | 161240 | `a72da690597bfa99d8eb6fc2ab090d18d8ad92ac2befd35db1c9e3662d8d8418` |
| `rtw8822c_fw.bin` | 202600 | `3deecb31210986d98cdbfb000391e08d602a6eee4ffc883969faa2b907ab03ba` |
| `rtw8812a_fw.bin` | 27030 | `abdcca4e8bf76ebfba23d433de310ffefebd0ff9d01990639d4cd9602b32b71a` |
| `rtw8821a_fw.bin` | 31898 | `4693ece655044d96f81bd3f3e8db14dc352b493219c4fd0a75788a6fbd9eac3c` |

En la consola se buscan en `firmware\wifi\` y luego en `firmware\`: el paquete de firmware del Manager no
admite carpetas y los deja sueltos.

## Cómo funciona

1. `wifi_usb_port` reclama la interfaz FF. En un combo espera primero al Bluetooth (25 s como mucho), porque
   al arrancar reinicia los endpoints del adaptador.
2. Su hilo lee firmware y tablas, arranca el chip y lo entrega a `wifi_thread`. Desde ahí todo rtw88
   corre en el hilo del Wi-Fi; los callbacks USB solo marcan y despiertan.
3. Envío: cola propia de 32 tramas, en orden, para que el PN de CCMP no se cruce. El permiso lo da
   `usb_bandwidth_policy`.
4. Cifrado: `wifi_core` pone la cabecera CCMP; el chip cifra y comprueba el MIC con la clave en su CAM.
5. Velocidad: la decide el firmware a partir de la máscara que se le da al asociarse.
6. Bluetooth: coex de rtw88, activa si la efuse dice que el chip comparte radio.

Límites de tiempo: control USB 0,5 s; bulk atascado 5 s; cancelación 1,5 s; tres reintentos separados
10 s. Si USB no devuelve una transferencia, el adaptador queda en cuarentena hasta reiniciar.

## Diferencias con rtw88 y límites

- Solo USB, una estación y un punto de acceso. Fuera: PCI, SDIO, modo AP, WoWLAN, escaneo por firmware,
  beamforming y SAR. WPA3 y PMF, desde W8 ([ARQUITECTURA.md](ARQUITECTURA.md)).
- Ahorro de energía apagado (IPS y LPS).
- **Agregación solo al recibir:** se acepta el Block Ack que pide el punto de acceso y `wifi_core` ordena las tramas; el
  chip las confirma solo. Al enviar no se agrupa: cada trama va por su cuenta. En consola, un RTS por cada 6 tramas
  en vez de uno por trama. En 150 s de subidas por FTP, pausas incluidas: 291 MB con agregación y 214 MB sin ella,
  aunque con mejor señal (-50 a -54 dBm frente a -57 y -58). La punta fue la misma: unos 30 Mbit/s.
- 20 MHz en 2.4 GHz; hasta 80 MHz en 5 GHz.
- Solo a 480 Mb/s: conectado a menor velocidad, se dice en el log y no se arranca.
- Un solo adaptador a la vez.
- Orden de bytes: `__le16` y `__le32` son estructuras; olvidar una conversión no compila.

## Modo CD: 0BDA:1A2B

Algunos adaptadores arrancan como un disco con el instalador de Windows. Es un ID compartido por varios
chips: solo tras el cambio se sabe cuál es. Los hechos salen de estas fuentes (no se copió código):

- [Correo de usb-storage](https://lkml.indiana.edu/hypermail/linux/kernel/2508.1/08137.html) y commit
  `a3dc32c635ba` de Linux: descriptores de 0BDA:1A2B (clase 08, producto "DISK"). 0BDA:A192 es un RTL8192FU,
  que este driver no cubre.
- [FreeBSD, `4c7dbe9f794f`](https://lists.freebsd.org/archives/dev-commits-src-all/2026-March/069936.html):
  cambia con START STOP UNIT (expulsar).
- [Foro de OpenWrt](https://forum.openwrt.org/t/solved-realtek-usb-wi-fi-shows-as-0bda-1a2b-disk-no-radio-switches-to-0bda-c812-rtl8822cu/252473):
  un RTL8822CU pasa de 1A2B a 0BDA:C812.

## Otras fuentes consultadas

- [Reparto de colas entre endpoints USB](https://lore.kernel.org/all/20230331121054.112758-1-s.hauer@pengutronix.de/) (Sascha Hauer).
- [Informe de envío en RTL8822BU](https://patchew.org/linux/20260531223349.5952-1-Volcomilluminated@airmail.cc/) y
  [en RTL8822CU](https://lore.kernel.org/linux-wireless/20230526055551.1823094-1-petter@technux.se/T/).
- [Coex del RTL8821A](https://lkml.iu.edu/2604.2/05090.html); el código portado ya lo trae.

## Pruebas

`tests/host/test_wifi_rtw88.cpp`: un chip simulado (registros, efuse, firmware, CAM) detrás del transporte.
Comprueba los cinco chips, los bytes exactos de los descriptores, WPA2, recepción con basura, coex, fallos USB
y memoria. No demuestra que una radio real funcione.
