# Issues del repositorio público y su estado en la 6.0

Los 28 abiertos se han vuelto a leer enteros el 27/12/2026 por la mañana, con todos los comentarios. En total son 73: 72 issues y el PR #69. Lo único hecho en GitHub ha sido reabrir el #38, a petición del autor.

**Nada está verificado en consola y ninguno se da por resuelto.** "Hecho" quiere decir que el cambio está en el código y pasa sus pruebas en PC.

## Nuevo desde la revisión anterior (25/12)

- **#73**: explica por qué un adaptador Bluetooth enchufado al encender no aparece nunca. Se comprobó leyendo el código, donde seguía igual, y **se ha corregido en X8A**.
- **#38**: el autor lo cerró el 26/12, pero cuatro minutos después escribió un informe con fallos que siguen. **Reabierto el 27/12.**
- **#64**: otra persona confirma que el `pploader.ini` que escribe el instalador está mal hecho. Además, su mando de Xbox original no se detecta si estaba enchufado al encender.
- **#70, #71 y #72**: respuestas del autor, sin logs. #72 es una pregunta.

## Cambios de la última revisión (27/12, por la mañana)

| Issue | Causa encontrada | Cambio |
|---|---|---|
| #60 | El descriptor del PowerA es idéntico al del BigBen `146B:0902`, que Linux sí sabe hacer vibrar | Vibración con ese formato de 8 bytes |
| #38, #40 | La consola tira los informes de mandos XInput que no miden 20 bytes justos; el Vader 4 Pro manda 32 | Parche de una instrucción en memoria, solo en 17559. Otra persona lo probó en su consola con ese mando |
| #38 | La orden de vibración de Flydigi iba cortada a 6 bytes; su informe mide 32 | Se manda entera, con otra vía si falla, y se lee la batería |
| #38 | Un mando de Switch que ya manda datos se quedaba sin el resto del saludo, y se apagaba | Se termina siempre el saludo, como en la 4.1 |
| #38, #61, #64 | Lo que estaba enchufado al encender y nadie reclamó no se volvía a ofrecer | Se vuelve a ofrecer una vez por arranque |
| #55 | El inicio mínimo había que activarlo a mano | Se prueba solo tras dos conexiones vacías |
| #53 | Dirección, hueco y código probados por el autor del issue en su consola | Parche opcional, **apagado**: `usbd_cfglen_patch=1` |

## Abiertos

| Issue | Qué pide | Qué hay en la 6.0 | Dónde | Estado |
|---|---|---|---|---|
| #32, #45 | Fantech `045E:028E`: botones mezclados | Lectura de XInput por HID y orden propio para ShanWan `2563:0575`. En su log el mando sale por la interfaz nativa de Xbox 360, que AnyLink no toca | `hid_parse.cpp`, `0e5d0cb` | Parcial |
| #33, #48 | No encuentra el firmware Realtek | Busca en más unidades y por ruta interna, y dice qué archivo falta | `firmware_store.cpp`, `7a57b1c` | Hecho, sin verificar |
| #34, #51 | Razer Wolverine V2: no aparece, o deja de responder al abrir un juego | Diagnóstico al cambiar de juego. Sin log reciente no se conoce la causa | `ampjack_bridge.cpp` | No hecho: falta un log |
| #35 | DS4: Start en juegos de Xbox original, botón PS y menú de XBGuard | PS y Options ya se mandaban bien. Para XBGuard solo hay diagnóstico (`[XV-PROBE]`) | `input_probe`, `7a57b1c` | Parcial |
| #37 | Mando Series por cable: congela la consola | Llamadas USB en orden, límites de espera y mejoras de BLE. No se sabe si era eso | `39776d0`, `19b2d40` | Parcial |
| #40 | Flydigi Direwolf 4: pasa solo a modo Xbox 360 y no responde | El parche de informes largos puede ser justo lo que le falta: en el PR de donde sale, otra persona cuenta que su Direwolf 4 funciona con el receptor | `xbox_hooks.cpp` | Hecho, sin verificar |
| #44 | DualSense por cable: se desconecta | Su micrófono ya no se captura y la vibración se manda con más cuidado | `usb_audio.cpp`, `66f28f4` | Parcial |
| #53 | Dongle ShanWan `2563:0555`: no termina de conectarse | Parche opcional con el código del autor del issue. Afecta a cualquier USB que falle al primer intento, por eso va apagado | `usbd_cfglen_policy.h`, `usbd_cfglen_patch=1` | Hecho y apagado, sin verificar |
| #55 | NexiGo NS32: se conecta y desconecta sin parar | Error de tiempos corregido, saludo completo, inicio mínimo automático tras dos intentos vacíos y freno tras 5 | `hid_stability_policy.h` | Hecho, sin verificar |
| #57 | Wi-Fi USB | Drivers AIC8800, Realtek y MediaTek, apagados por defecto | `src\wifi`, W0 a W9 | Hecho, sin verificar. No se comenta ni se cierra |
| #59 | Cuelgue con RTL8153 detrás de un hub | Menos reintentos y cambios de enlace con más cuidado. **Sin causa demostrada** | `7a57b1c`, `92000d0` | Parcial |
| #60 | Vibración del PowerA `20D6:576D` | Vibra con el formato de su gemelo BigBen: motor pequeño encendido o apagado, motor grande con fuerza | `rumble_proto.h` | Hecho, sin verificar |
| #61 | Orbita `20BC:5500` | Su último log no muestra el receptor, que estaba puesto al encender. Ahora los puertos sin reclamar se vuelven a ofrecer. Además, vibración Betop e informe de dispositivo | `usb_bt_driver.cpp` | Parcial: la causa puede ser otra |
| #62 | Botón Guía con XBGuard | El gancho de respaldo de la 5.3 se conserva. No hay log del plugin | `guide_panel.cpp` | Parcial |
| #63 | Mandos de Wii | Botones, Nunchuk, Classic, Pro, guitarras y adaptadores de GameCube | `wii_ext.*`, `0e5d0cb`, `18f7bd6` | Hecho, sin verificar |
| #64 | No funciona en Peer Pressure | `pploader.ini` con el formato y en el sitio que lee pploader, y aviso de por qué no cargó. El mando de Xbox original puesto al encender se vuelve a ofrecer | `3d8ec7c`, `1288749`, `usb_bt_driver.cpp` | Parcial, sigue abierto |
| #65 | EasySMX D10: botones que se pulsan solos | Nada propio: no da VID:PID ni log | — | No hecho: faltan datos |
| #66 | El teclado de la consola se cierra con el panel de la Guía | El panel solo mira las pantallas de la Guía | `guide_hook_policy.h`, `3d8ec7c` | Hecho, sin verificar |
| #67 | Se reinicia al jugar con audio | Correcciones de memoria y USB en sesiones largas, y diagnóstico. No hay log | `39776d0`, `83baf25` | Parcial, sin causa conocida |
| #68 | Se reinicia tras unos 20 minutos | Varios fallos corregidos (`BLOQUEO_68.md`) y registro `[SALUD]`. **Sin causa demostrada** | `39776d0`, `92000d0` | Parcial |
| #69 (PR) | Guitarras de Rock Band 4 | Integrado, con elección de subtipo. Hay que mantener el crédito a su autor | `gip.c`, `b3e51c1`, `b0779ab` | Hecho, sin verificar |
| #70 | GameSir G7 HE: se desconecta en Halo (Xbox original) | Revisión de los ganchos con los juegos de Xbox original. No hay log | `40d4c0e` | Parcial |
| #71 | Flydigi Dunefox: conectado, pero no se lee | Mismo síntoma que el #38 y el #40, así que el parche de informes largos puede ayudar. No da VID:PID ni log | `xbox_hooks.cpp` | Parcial: faltan datos |
| #72 | ¿Va más rápido NetISO con Ethernet USB? | Es una pregunta. El Ethernet USB ya existía; la mejora con NetISO no está medida | `src\usb_enet` | Nada que hacer |
| #73 | Adaptador Bluetooth enchufado al encender: no se encuentra | Un puerto que no contesta se vuelve a ofrecer a la consola una vez, en lugar de fiarse de una identidad que puede ser de otro aparato | `usb_bt_driver.cpp`, `bt_recover_policy.h`, X8A | Hecho, sin verificar |

## El informe del #38

| Lo que cuenta (con la última versión publicada) | En la 6.0 |
|---|---|
| Modo Xbox 360, por cable y con dongle: no se lee nada | Causa encontrada: informes de 32 bytes. Parche en memoria. La parte HID del mismo mando ya no se usa, para que no salga un segundo jugador |
| Modo Switch por cable: lento y se apaga | El saludo se cortaba al llegar el primer dato. Ahora se completa siempre |
| Modo DInput por cable (`04B4:2412`): sin vibración ni batería | Orden de vibración de 32 bytes, repetida cada 50 ms, y con otra vía si falla. La batería se pregunta una vez por minuto |
| Modo "Bluetooth por cable": perdió la vibración | Si se presenta como `04B4:2412`, le vale el cambio anterior. El informe no da el VID:PID |
| AIC8800D80 `368B:8D81`: se queda como disco | Hay cambio de modo y driver (W1, W2 y W5), sin verificar |
| Audio USB C-Media `0D8C:0014`: funciona al enchufarlo y no tras reiniciar | El audio puesto al encender no se volvía a ofrecer nunca. Ahora sí, y si no contesta a la primera se reintenta 3 veces |

## Cerrados

| Issues | De qué iban | En la 6.0 |
|---|---|---|
| #1, #2, #15, #16, #21, #22, #28, #56 | Mandos por cable que no van o congelan | Se conserva lo que los arregló. #22, #28 y #56 los confirmó el usuario |
| #3, #6, #24, #25, #26 | Dongles de 2,4 GHz (8BitDo, ShanWan, GameSir, GuliKit) | Se conservan sus reglas. El usuario del #24 confirma que conecta al encender en 10 o 15 segundos |
| #4, #7, #17 | DualShock, auriculares y botones en Aurora | Se conserva |
| #5, #20, #29, #30, #36 | El plugin no carga o el Manager no lo ve | Instalador, comprobación del plugin y avisos nuevos |
| #8, #9, #11, #12, #13, #14, #27 | Arranque, luz roja, USB y Wi-Fi interno | Más el arranque seguro (`safe_boot`) |
| #10, #39, #41 | UsbdSecPatch ya puesto en la NAND | Se detecta y no se vuelve a escribir |
| #18, #23, #31, #43, #46, #47, #50, #52, #54 | Adaptadores Bluetooth y firmware | #18, #43 y #50, confirmados. En #31 y #46 el último mensaje del usuario dice que **seguía fallando** en 4.0 y 4.1; la 6.0 cambia esa parte, sin verificar |
| #19 | Créditos | Se mantienen |
| #38 | Flydigi Vader 4 Pro y AIC8800 | Reabierto: ver arriba |
| #42 | `config.ini` ignorado al arrancar | Confirmado por el usuario. X8A corrige un caso parecido: unidad que tarda en aparecer durante un arranque mínimo |
| #49 | Mando 1537 con el adaptador inalámbrico | Confirmado por el usuario |
| #58 | La Guía no muestra la temperatura | Se conserva lo de la 5.3 |

## Borrador de respuesta para el #73 (no publicado)

> Thank you, your analysis was right: when the parked port does not answer, the plugin trusted a shared descriptor that belonged to another device. v6.0 now offers that port to the console again, once per boot and without a bus reset. **This has not been verified on a console yet.**
> Please test: leave the dongle plugged in, power the console on and wait one minute. Then send `AnyLink360.log`; the line to look for is `[BT-COLD] Puerto sin identificar`.

Los demás borradores están en `RESPUESTAS_ISSUES_v6.md`.
