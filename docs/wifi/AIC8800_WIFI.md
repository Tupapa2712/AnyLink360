# Wi-Fi del AIC8800D80

Cómo funciona y qué hace AnyLink. **Sin verificar en consola.** Fuente de los hechos:
[radxa-pkg/aic8800](https://github.com/radxa-pkg/aic8800), commit `d0b8883c`, carpeta `aic8800_fdrv` (USB).
Su licencia está sin aclarar (`docs/LICENCIAS_v6.md`): aquí se resume con palabras propias y el código de
AnyLink se ha escrito desde estos hechos. Todos los números van en little-endian.

## Firmware

Lo carga el mismo cargador del Bluetooth ([AIC8800_BT.md](AIC8800_BT.md): archivos, carpetas, orden,
registro del chip y variantes U02 y H). El archivo principal (`fmacfw_...`) es el del Wi-Fi: **un firmware ya cargado sirve para los dos** y no
hay una segunda descarga. Con el firmware en marcha, el adaptador es A69C:8D81 (o 8D83, o 368B:8D81) y su
interfaz Wi-Fi es la de clase FF: la 2 junto al Bluetooth, la 0 si el adaptador no lo tiene.

## Transporte USB

| Endpoint bulk de la interfaz FF | Uso |
|---|---|
| 1.º de entrada | datos recibidos, y también mensajes |
| 2.º de entrada | mensajes |
| 1.º de salida | datos |
| 2.º de salida | mensajes |

Solo alta velocidad (512 bytes por paquete). Una lectura trae varios paquetes seguidos. **Los de datos van pegados,
sin relleno** (el relleno a 4 es de SDIO); los de mensaje sí ocupan un múltiplo de 4:

- **Datos** (bit `10h` del tipo a 0): los 2 primeros bytes son la longitud de la trama 802.11; delante van
  60 bytes con señal, estado de descifrado (bits 2 a 4; 3 es CCMP-128) y avisos (bit 5: hay que reordenar).
  La cabecera CCMP y el MIC siguen en la trama.
- **Mensaje** (tipo `11h`), **acuse de envío** (`12h`) y **texto de depuración** (`13h`, se ignora).

Al enviar, 4 bytes de cabecera USB, 28 de descriptor (longitud, acuse, destino, origen, tipo, cola, TID,
interfaz y estación) y la carga **sin** cabecera Ethernet: la trama 802.11 la arma y cifra el firmware. Si
el total sale múltiplo de 512 se añade un byte, para no necesitar un paquete vacío.

## Mensajes

Número = tarea × 1024 + orden. La respuesta es el número siguiente, salvo la búsqueda. Se envía uno cada vez.

| Paso | Mensaje | Contenido |
|---|---|---|
| 1 | 0400h, tarea de depuración | leer 0x40500000: modelo |
| 2 | MM 123 | arrancar la pila; contesta si hay 5 GHz |
| 3 | MM 128 | texto de versión |
| 4 | MM 119 | potencia por tasa |
| 5 | MM 105 | calibrar la radio (puede tardar segundos) |
| 6 | MM 115 | MAC |
| 7, 8 | MM 0, MM 4 | reinicio y versión de la parte 802.11 |
| 9, 10 | ME 0, ME 2 | capacidades y canales del país |
| 11 | MM 2 | encender |
| 12 | MM 101 | **convivencia**: 1 si el adaptador tiene Bluetooth |
| 13 | MM 6 | crear la interfaz de estación |

- **Búsqueda:** SCANU 0 con canales y nombres; contesta SCANU 9 (aceptada), un SCANU 4 por red (con el
  beacon entero) y SCANU 1 al terminar.
- **Conexión:** SM 0 con nombre, BSSID, canal y elemento RSN. El firmware autentica y asocia, y avisa con
  SM 2 (estado, estación, QoS). SM 3 desconecta; SM 5 avisa de un corte; MM 67, de que se pierde la señal.
- **Claves:** MM 36 y MM 38. **El saludo WPA2 no lo hace el firmware:** las tramas EAPOL llegan y salen
  como datos y lo resuelve `wifi_supplicant` (W3). ME 4 abre el puerto cuando están las dos claves.
- **Avería:** MM 149 y 150 avisan de que el firmware se ha parado.

## Convivencia con el Bluetooth

El reparto de la antena lo hace el firmware y solo necesita MM 101. El reparto del USB lo hace AnyLink:

- Cada interfaz es un nodo distinto de USBD. `AicWifiUsb_MatchInterface` solo acepta la FF, y con `wifi=1`;
  la Bluetooth sigue su camino de siempre. Con `wifi=0` la función sale antes de mirar nada.
- El Wi-Fi **espera a que el Bluetooth tenga su dirección** (25 s como mucho) y nunca cambia la configuración
  USB del combo: hacerlo reiniciaría los endpoints del Bluetooth.
- `usb_bandwidth_policy.h`: antes de cada envío y de volver a pedir datos se mira si hay HCI pendiente,
  audio Bluetooth y cuántos mandos hay (`UsbBt_GetBandwidthLoad`). Los informes HID de salida no se cuentan
  aparte: los de Bluetooth van por HCI. Lo recibido también se descuenta.
- Lo recibido es `BytesTransferred` (+1Ch de la petición USBD). La longitud de +18h es la pedida y USBD no la
  cambia: usarla procesa restos de la transferencia anterior y cobra 20 KB por cada una.
- Al desenchufar, cada nodo se cierra por su lado: el Wi-Fi cancela, espera 1,5 s y avisa a USBD desde su
  propio hilo. Si algo no termina, cuarentena hasta reiniciar, sin tocar el Bluetooth.

## Qué hace AnyLink

- `aic8800/aic_wifi.*`: mensajes, puesta en marcha, claves, orden de recepción, A-MSDU y envío. Sin USB.
- `aic8800/aic_wifi_usb.*`: el nodo USB, las transferencias y su hilo. Pone en marcha el adaptador y se lo
  entrega a `wifi_thread`. Tres reintentos, uno cada 10 s.
- `wifi_link.*`: busca, elige red, conecta y reintenta (1, 3, 8, 15, 30 y 60 s; 60 s con clave mala).
- `wifi_ini.*`: redes guardadas.
- Anuncia HT y VHT de un flujo hasta 80 MHz, sin ahorro de energía. No anuncia 802.11ax: con un router
  Wi-Fi 6 funciona como 802.11ac.
- La recepción comprueba el número de paquete CCMP y descarta repetidas, fragmentos, tramas en claro en
  una red cifrada y A-MSDU falsificados.

## `wifi.ini`

Junto a `config.ini`. Lo escribe la pantalla Wi-Fi del Manager (a través del plugin); también se puede escribir a mano:

```
adapter=0E8D:7961 driver=mt7921 mode=auto connect_ms=900 dhcp_ms=1200 signal=-52
ssid="MiRed"
password="mi clave"
ssid="OtraRed"
password="otra clave"
hidden=1
security=wpa2
auto=0
```

- Cada `ssid=` empieza una red, por orden de preferencia; ocho como mucho. Sin `password=`, red abierta.
  Las comillas son opcionales y conservan espacios en los extremos: el formato de W5 a W7 sigue valiendo.
- `ssid_hex=` y `password_hex=`: lo mismo en hexadecimal, cuando el texto no cabe en una línea normal.
- `hidden=1` si la red no anuncia su nombre. `security=wpa2` o `wpa3` la fija; sin la línea, automática.
  `auto=0`: solo se conecta al elegirla en el Manager.
- `adapter=`: driver que funcionó con ese VID:PID y sus medidas; `mode=manual` si se eligió a mano. Ocho como mucho.
- El único que escribe es el plugin, con `wifi.ini.new` y sustitución. Lo que no entiende se guarda antes en
  `wifi.ini.bak`. **Los comentarios escritos a mano se pierden al guardar desde el Manager.** Máximo, 4096 bytes.
- Se vuelve a leer en cada búsqueda: no hace falta reiniciar. Conectado, un cambio no corta la conexión.
- **La clave se guarda sin cifrar**: quien tenga la unidad puede leerla. Nunca va al log ni al informe de
  problema; lo comprueba `test_wifi_aic8800`. Si la red es abierta y el archivo trae clave, no se conecta.

## Dónde se para

Líneas `[WIFI-AIC]`, en este orden: `firmware en marcha` · `abierta` · `Chip` · `Version del firmware` ·
`MAC` · lista de redes · `Conectando a` · `Autenticacion y asociacion` · `Asociado` · `Puerto abierto` ·
`Enlace listo` · `DHCP: la consola pide direccion` · `DHCP: la consola tiene direccion`. Un paso sin
respuesta sale como `sin respuesta al paso "..."`. El Manager enseña el estado en Bluetooth, en 7 idiomas.

## Límites conocidos

- Nada de esto ha hablado con un adaptador real. Los valores de potencia y calibración son los del paquete
  de Radxa; si una versión del firmware cambia un mensaje, se verá en la puesta en marcha.
- El ancho en 2.4 GHz lo decide el firmware: su mensaje de capacidades no distingue bandas y se anuncian
  40 MHz. Puede molestar al Bluetooth.
- Adaptador ya en marcha antes de cargar el plugin: el Bluetooth se recupera con la búsqueda en frío, el
  Wi-Fi solo si USBD vuelve a ofrecer el adaptador. Si no aparece, desenchufar y enchufar.
- Con el Wi-Fi reclamado, la búsqueda en frío del Bluetooth no toca ese adaptador (regla anterior: nodo con
  una interfaz en uso). Solo afecta si el Bluetooth falla y no vuelve solo: reconectar.
- Un adaptador AIC a la vez. Sin WPA3 ni PMF (el Manager no los ofrece con él), 802.11r ni cambio de red sin cortar.
- Un cambio de `wifi_country` se aplica al reconectar el adaptador o al reiniciar.
