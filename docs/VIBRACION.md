# Vibración de los mandos (X14)

Nada de esto se ha probado en consola. Lo que sigue es lo que hace el código, de dónde sale y qué falta.

## Dónde está

| Archivo | Qué decide |
|---|---|
| `src\rumble_policy.h` | Cuándo se envía, cuándo se reintenta y cuándo se para. Sin XDK, con el reloj por parámetro |
| `src\rumble_proto.h` | Qué formato recibe cada mando USB y sus bytes |
| `src\rumble_radio.h` | Plazos por Bluetooth y bytes de Xbox por BLE |
| `src\rumble_hd.h` | HD rumble de Switch (convertido de SDL) |
| `src\pad_types_sdl.h` | Tabla de tipos de mando de SDL: 583 VID:PID en 1638 bytes. La genera `scripts\gen_pad_types.py` |

## USB (`ServiceSlotRumble` en `usb_hid.cpp`)

- Nunca espera al mando: encola, y en la vuelta siguiente (10 ms) mira si terminó. Un mando mudo no retrasa a los demás ni su propia lectura.
- Si un envío no termina en 150 ms (interrupción) o 250 ms (control), se cancela una vez, y no se reutiliza hasta que USBD lo devuelve.
- Tras un fallo reintenta a los 100, 200, 400 ms… hasta 8 s. Una parada, como mucho cada segundo. Antes se rendía para siempre.
- Una parada que nadie necesita (el mando nunca vibró) se abandona a los 6 intentos, para no llenar de STALL a un mando sin vibración.

## Qué formato recibe cada mando

El orden es: familia de AnyLink, tabla de marcas, fabricantes que ya recibían XInput, tabla de SDL y, al final, formato desconocido.

| Mando | Formato | Fuente |
|---|---|---|
| XInput por cable, PS3, PS4, PS5 y XID | Los mismos bytes que antes | - |
| PowerA PS3 `20D6:576D` (#60) y BigBen `146B:0902` | `02 08`, motor pequeño 0/1, motor grande 0-255, `FF` y ceros (8 bytes) | hid-bigbenff; captura en el foro de GIMX |
| Flydigi V1 `04B4:2412` (#38) | `05 0F`, motor grande, motor pequeño y ceros (32 bytes), cada 50 ms | flydigi-spacestation-linux (solo el dato) y SDL |
| Switch Pro y Joy-Con (y los que se presentan como `057E`) | HD rumble; 30 ms mínimo entre envíos y refresco a los 50 ms | SDL |
| Licenciados de PS4 y PS5 (Hori, Nacon, Razer…) | Los de PS4/PS5, solo si su informe 0x03 dice que vibran. Razer PS4 y Nacon `3285:0D18/0D19` no contestan y vibran igual | SDL |
| Adaptador GameCube `057E:0337` | `11` y un byte por puerto; solo mando con cable y adaptador con su segundo USB conectado | SDL |
| DragonRise `0079:0006` | `51`/`F3` y `FA FE` | hid-dr |
| GreenAsia `0E8F:0012` | `51` y `FA FE` | hid-gaff |
| PantherLord `0810:0001/0002`, `0E8F:0003`, `0F30:0111` | Bytes 2 y 3 | hid-pl |
| SmartJoy, Mayflash, Betop, Mega World, Zeroplus y Logitech | El de su driver | hid-sjoy, hid-mf, hid-betopff, hid-megaworld, hid-zpff, hid-lgff, hid-lg2ff |
| 8BitDo, GameSir, iPega, ShanWan, EasySMX, Flydigi 2,4 GHz | Siguen con el paquete XInput: no hay fuente de cuál de sus modos lo entiende | - |
| Formato desconocido, sea o no conocida la marca (Hori, PDP o Mad Catz de PS3, instrumentos…) | El paquete XInput de la 5.3 si tiene endpoint OUT, no usa Report ID y no declara una salida menor de 8 bytes | - |
| Mandos de Switch solo de entrada (Hori, PDP, PowerA con cable) y Hitbox RP2040 `2E8A:0003` | Nada: no tienen motores | SDL (los de Switch) |

Los formatos de marca van por SET_REPORT con el Report ID y el tamaño que declara el descriptor, y solo si caben. Ninguno manda nada hasta que el juego pide vibración.

Los clones XInput reciben, antes del LED, la lectura `C1 01 0100` de 20 bytes que hacen xpad y SDL. Solo si la interfaz es FF/5D/01. Si falla, se sigue igual.

## Bluetooth y BLE

| Mando | La orden dura | Reenvío |
|---|---|---|
| Xbox por BT y por BLE | 2,55 s | Cada 2 s |
| DualShock 3 | Unos 5 s | Cada 2 s |
| Switch Pro y Joy-Con | Corta | Cada 50 ms |
| DualShock 4, DualSense y Wii | No caduca | No hay |

- El reenvío se corta a los 10 s de la última petición del juego: con el juego en pausa el mando se para. Al cambiar de título se manda la parada, como antes.
- Si no hay créditos ACL se repite en la vuelta siguiente; la parada no se pierde. El reenvío cede su turno al audio 400 ms como mucho (`HasSpareAclCredit`).
- BLE: los valores intermedios salían mal (se convertía el número de 16 bits como si fuera de 8).
- DualShock 4 de terceros: sin cambios. SDL les habla distinto, pero por Bluetooth AnyLink no conoce el VID real, y los GameSir funcionan con el informe 0x11 de ahora.

## Xbox One por cable (AmpJack, `core\gip.c`)

- PowerA `24C6:541A/542A/543A`: impulso de motores y parada 10 ms después; sin él no mandan botones.
- PDP `0E6F:0165` y Hori `0F0D:0067`: acuse de identificación si no se anunciaron.
- PDP y PowerA que no se anuncian: se les pregunta a los 0,5 s (antes 1,5) y reciben el saludo corto.
- Motores de gatillo: solo Microsoft (`045E`), como SDL. En otras marcas no existen o zumban.
- La familia GIP de `usb_hid.cpp` no se usa: a esos mandos los lleva AmpJack.

## Lo que no se sabe

- PowerA PS3 `20D6:576D` (#60): el formato es el de un mando con el mismo descriptor; falta probarlo en este.
- Flydigi `04B4:2412` (#38): falta confirmar por cable que vibra con el informe completo.
- Un endpoint que se queda detenido tras un STALL puede necesitar CLEAR_FEATURE. No se manda: no consta cómo lo trata USBD.
- Mandos de tipo Switch Pro de otras marcas con descriptor propio (`0F0D:00F6`, `0E6F:018C`, `33DD:0018`): no vibran.

## Para el mapeo por mando (X2 y X13)

Conviene guardar por VID:PID y transporte, no por slot. `PadType_Lookup(vid, pid)` da el tipo de los mandos que AnyLink no conoce. Los formatos de `RumbleProto` son un buen valor para una opción manual si alguien informa de un mando mal clasificado.

## Fuentes

- SDL, commit `903bb11fb932a7808892210f9ad359d8561f8191` (zlib): `controller_list.h`, `SDL_hidapi_switch.c`, `_ps4.c`, `_ps5.c`, `_xbox360.c`, `_xboxone.c`, `_gamecube.c`. La tabla de tipos y la codificación HD son versiones modificadas; de lo demás, solo hechos.
- Linux, commit `a79543c10b2022bbe6bc557a4c2f945f3b959e9e` (GPL-2.0-or-later): `xpad.c`, `hid-bigbenff.c`, `hid-dr.c`, `hid-gaff.c`, `hid-pl.c`, `hid-sjoy.c`, `hid-mf.c`, `hid-betopff.c`, `hid-megaworld.c`, `hid-zpff.c`, `hid-lgff.c`, `hid-lg2ff.c`, `hid-sony.c`, `hid-playstation.c`, `hid-nintendo.c`, `hid-microsoft.c`. Solo hechos, sin código.

Pruebas en PC: `test_rumble_policy`, `test_rumble_proto` (deja en `build\host_msvc\test_rumble_proto\cambios.txt` los VID:PID cuyos bytes cambian respecto a X12b), `test_rumble_radio` y `test_gip_start`.
