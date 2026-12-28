# AnyLink 360 6.0: informe completo y comparativo con la 5.3

27/12/2026. Compilación `20261227-0559+9f970524`.

**Nada de la 6.0 está probado en una consola.** Está compilada y pasa las pruebas en el PC (107 grupos de pruebas, sin fallos), que comprueban la lógica, no el hardware. "Hecho" significa aquí "escrito y probado en el PC".

## Lo más importante

- **#60 (PowerA de PS3):** ahora debería vibrar. Su descriptor es idéntico al de otro mando cuyo formato sí se conoce, y se usa ese.
- **#38 (Flydigi Vader 4 Pro):** reabierto. Encontré en el código una causa para el modo Xbox 360, el modo Switch, la vibración y la batería en DInput, y el audio C-Media tras reiniciar.
- **Issues abiertos:** leídos los 28 enteros. 11 tienen solución escrita, 13 están a medias y 4 siguen sin cambio propio. **No todos quedan resueltos:** en varios falta un log o no se conoce la causa. Detalle en la sección 4.
- **De la 5.3 no falta ninguna función**, pantalla, ajuste ni dispositivo.
- **La imagen del plugin queda muy justa:** ocupa 0x1FA000 de un máximo de 0x200000, es decir, quedan 24 KB. Antes quedaban 32. Funciona igual, pero la próxima función grande obligará a liberar sitio.

## Qué probar primero

Usa `PRUEBA_v6.0_FINAL_XBOX360` y cópiala entera otra vez: la que tenías es anterior a estos cambios. La guía es `PRUEBAS_Y_LOGS.md`.

1. Guarda tu copia de seguridad y aprende a entrar en modo seguro: **LB + RB** mientras enciende.
2. Arranque en frío y tres reinicios.
3. **Tus mandos de Xbox 360, por cable e inalámbricos, deben ir igual que siempre.** Es lo que más importa comprobar, porque el arreglo del #38 cambia una instrucción de la consola en memoria.
4. Tu adaptador Bluetooth, audio y red de siempre, puestos al encender. Espera un minuto.
5. Lo nuevo del #38 y #60: pruebas N1 a N7 de la guía.

Si algo va mal, copia `AnyLink360.log` antes de reiniciar.

# 1. Lo último: #60, #38 y repaso de issues

| Issue | Qué pasaba | Qué hace ahora | De dónde sale |
|---|---|---|---|
| #60 PowerA PS3 `20D6:576D` | Se le mandaban órdenes de DualShock 3, que no entiende | Vibra con su formato de 8 bytes. El motor pequeño solo admite encendido o apagado | Driver `hid-bigbenff` de Linux y una captura del foro de GIMX |
| #38 y #40, modo Xbox 360 | La consola solo acepta informes de 20 bytes; el Vader 4 Pro manda 32 y se tiraban | Acepta también los más largos. Solo en el dashboard 17559 y si el código es exactamente el esperado | hiddriver360, PR 123: otras personas lo probaron en su consola |
| #38, DInput por cable | La orden de vibración iba cortada a 6 bytes de 32 | Se manda entera y se repite. También se lee la batería | Proyectos públicos sobre Flydigi (solo datos) |
| #38, modo Switch por cable | El saludo se interrumpía al llegar el primer dato, y el mando se apagaba | El saludo se completa siempre, como en la 4.1 | Comparación con la 4.1 |
| #38 audio C-Media, #61, #64 | Lo que estaba puesto al encender y nadie reclamó no se volvía a ofrecer | Se vuelve a ofrecer una vez por arranque. El audio, además, se reintenta 3 veces | Logs de los issues |
| #55 NexiGo NS32 | Había que activar a mano el inicio mínimo | Se prueba solo tras dos conexiones sin datos | Logs del issue |
| #53 ShanWan `2563:0555` | La consola pide un descriptor más largo de lo que el dongle contesta | Arreglo incluido pero **apagado**: `usbd_cfglen_patch=1` en `config.ini` | El autor del issue lo probó en su consola |

En Cloud y en modo seguro no se aplica ni el parche de mandos, ni el del #53, ni se vuelve a ofrecer nada.

# 2. Comparativo 5.3 y 6.0

## En cifras

| | 5.3 | 6.0 |
|---|---|---|
| Funciones entre plugin y Manager | 75 | 97 (las 75 siguen con el mismo número) |
| Ajustes del plugin | 45 | 77 |
| Pantallas del Manager | 17 | 31 |
| Dispositivos con reglas propias | 126 | 910 |
| Idiomas | 7 | 7, con un solo ajuste para todo |
| Archivos de pruebas en el PC | 4 | 105 |
| Variantes | RGH/JTAG, XeUnshackle, Peer Pressure | Las mismas |

## Función por función

| | 5.3 | 6.0 |
|---|---|---|
| **Wi-Fi por USB** | No | Realtek, MediaTek y AIC8800D80; redes abiertas, WPA2 y WPA3 (AIC8800, sin WPA3). Apagado por defecto |
| **Internet desde un Android por cable** | No | Sí, apagado por defecto |
| **Ethernet USB** | Realtek y ASIX | Igual, con menos reintentos y mejor trato de los cortes de enlace |
| **Adaptadores Bluetooth + Wi-Fi** | Solo Bluetooth, en algunos | Los dos a la vez en los compatibles; los que arrancan como disco cambian solos |
| **Firmware MediaTek** | Probaba archivos a ciegas | Elige el archivo leyendo el chip |
| **Bluetooth LE** | Conexión básica | Reconexión tras reiniciar, mantiene el mando despierto y desconexión confirmada |
| **Mapeo de mandos** | A mano | Automático en 381 modelos más, y asistente de "pulsa cada botón" |
| **Probador de mandos** | Sencillo | Con el dibujo de tu mando |
| **Mandos de Wii** | Wii Remote y Nunchuk, con botones mal leídos | Corregidos, más mando clásico, Wii U Pro, guitarras y Wii Remote de lado |
| **Adaptador GameCube** | Un mando | Los cuatro |
| **Vibración** | Se rendía si fallaba un envío | Reintenta, no bloquea y añade formatos para más marcas |
| **Guitarras Rock Band 4** | No | Sí (PR #69) |
| **Volantes y pedales** | Lectura básica | Con calibración |
| **Teclado y ratón** | Sí | Además, invertir X, ratón a stick y puntería directa en algunos juegos sin conexión |
| **Perfiles por juego** | No | Sí |
| **Panel de la Guía** | Barra de volumen | Pestañas de sonido, micrófono, Bluetooth y Wi-Fi |
| **Actualizador** | A veces solo cambiaba el plugin | Todo o nada, con copia y vuelta atrás |
| **Instaladores** | Quitaban plugins incompatibles por defecto | Preguntan antes: esa opción empieza apagada |
| **Asistentes** | No | Bluetooth y Wi-Fi, paso a paso |
| **Copia de los ajustes** | No | A un USB, con frase si quieres guardar contraseñas |
| **Reiniciar un dispositivo** | Había que desenchufarlo | Desde el Manager o el panel |
| **Teclado en pantalla** | El de la consola | Uno propio |
| **Teles 4:3 y SD** | Se cortaban textos | Diseño propio |
| **Sonidos del Manager** | No | Sí, propios |
| **Informe de problemas** | Log | Informe con código QR; no se envía nada solo |
| **Arranque seguro** | Un archivo de bloqueo | Tras dos arranques fallidos arranca sin controladores; también con LB + RB |
| **Cloud Gaming Mode** | Encendido o apagado | Además, "una sola vez" |
| **Imágenes de Aurora y otros** | Las antiguas | Nuevas y sin número de versión; tus capturas no se tocan |
| **Memoria** | Todo cargado siempre | Lo opcional se pide solo si el dispositivo está |
| **Comprobación de descargas** | Suma SHA-256 | SHA-256 y, además, firma digital |

## Lo que cambia respecto a lo que ya funcionaba

- **Orden de botones** en 18 mandos con cable para Switch y en el ShanWan `2563:0575`, además de los que ahora conoce el mapeo automático. Se apaga con `known_base=0`.
- **Wii Remote y Nunchuk:** botones corregidos.
- **PowerA PS3:** otro formato de vibración.
- **Encendido por defecto y nuevo:** mantener despiertos los mandos BLE, arranque seguro, cierre de dispositivos antes de reiniciar, cambio de modo de adaptadores que arrancan como disco, aviso de actualizaciones, sonidos, informes largos de mandos por cable y volver a ofrecer lo que estaba puesto al encender.
- Tu `config.ini` de la 5.3 se conserva línea a línea; solo se añaden ajustes.

# 3. Estabilidad

Se corrigieron fallos reales de memoria y de orden en el USB: recuperación del Bluetooth con transferencias en marcha, paquetes mal contados con varios mandos, llamadas a disco desde código que no puede esperar y una cola que podía perder peticiones. El log ya no para la consola si el USB es lento, y tiene un tamaño máximo.

**Ninguno está demostrado como causa de los reinicios de #59, #67 y #68.** Por eso la 6.0 añade diagnóstico: `[SALUD]`, `[DIAG-MEM]`, `[DIAG-RED]` y `[DIAG-TITLE]`.

# 4. Los 28 issues abiertos, más el PR #69

| Issue | Qué pide | Qué hay en la 6.0 | Estado |
|---|---|---|---|
| #32, #45 | Fantech `045E:028E`: botones mezclados | Lectura de XInput por HID y orden propio para ShanWan `2563:0575`. En su log el mando sale por la interfaz nativa de Xbox 360, que AnyLink no toca | Parcial |
| #33, #48 | No encuentra el firmware Realtek | Busca en más unidades y por ruta interna, y dice qué archivo falta | Hecho, sin verificar |
| #34, #51 | Razer Wolverine V2: no aparece, o deja de responder al abrir un juego | Diagnóstico al cambiar de juego. Sin log reciente no se conoce la causa | No hecho: falta un log |
| #35 | DS4: Start en juegos de Xbox original, botón PS y menú de XBGuard | PS y Options ya se mandaban bien. Para XBGuard solo hay diagnóstico (`[XV-PROBE]`) | Parcial |
| #37 | Mando Series por cable: congela la consola | Llamadas USB en orden, límites de espera y mejoras de BLE. No se sabe si era eso | Parcial |
| #38 | Flydigi Vader 4 Pro, AIC8800 y audio C-Media | Todo lo de la sección 1. Para el AIC8800 ya había cambio de modo y driver | Hecho, sin verificar |
| #40 | Flydigi Direwolf 4: pasa solo a modo Xbox 360 y no responde | El parche de informes largos puede ser justo lo que le falta: en el PR de donde sale, otra persona cuenta que su Direwolf 4 funciona con el receptor | Hecho, sin verificar |
| #44 | DualSense por cable: se desconecta | Su micrófono ya no se captura y la vibración se manda con más cuidado | Parcial |
| #53 | Dongle ShanWan `2563:0555`: no termina de conectarse | Parche opcional con el código del autor del issue. Afecta a cualquier USB que falle al primer intento, por eso va apagado | Hecho y apagado, sin verificar |
| #55 | NexiGo NS32: se conecta y desconecta sin parar | Error de tiempos corregido, saludo completo, inicio mínimo automático tras dos intentos vacíos y freno tras 5 | Hecho, sin verificar |
| #57 | Wi-Fi USB | Drivers AIC8800, Realtek y MediaTek, apagados por defecto | Hecho, sin verificar. No se comenta ni se cierra |
| #59 | Cuelgue con RTL8153 detrás de un hub | Menos reintentos y cambios de enlace con más cuidado. **Sin causa demostrada** | Parcial |
| #60 | Vibración del PowerA `20D6:576D` | Vibra con el formato de su gemelo BigBen: motor pequeño encendido o apagado, motor grande con fuerza | Hecho, sin verificar |
| #61 | Orbita `20BC:5500` | Su último log no muestra el receptor, que estaba puesto al encender. Ahora los puertos sin reclamar se vuelven a ofrecer. Además, vibración Betop e informe de dispositivo | Parcial: la causa puede ser otra |
| #62 | Botón Guía con XBGuard | El gancho de respaldo de la 5.3 se conserva. No hay log del plugin | Parcial |
| #63 | Mandos de Wii | Botones, Nunchuk, Classic, Pro, guitarras y adaptadores de GameCube | Hecho, sin verificar |
| #64 | No funciona en Peer Pressure | `pploader.ini` con el formato y en el sitio que lee pploader, y aviso de por qué no cargó. El mando de Xbox original puesto al encender se vuelve a ofrecer | Parcial, sigue abierto |
| #65 | EasySMX D10: botones que se pulsan solos | Nada propio: no da VID:PID ni log | No hecho: faltan datos |
| #66 | El teclado de la consola se cierra con el panel de la Guía | El panel solo mira las pantallas de la Guía | Hecho, sin verificar |
| #67 | Se reinicia al jugar con audio | Correcciones de memoria y USB en sesiones largas, y diagnóstico. No hay log | Parcial, sin causa conocida |
| #68 | Se reinicia tras unos 20 minutos | Varios fallos corregidos (`BLOQUEO_68.md`) y registro `[SALUD]`. **Sin causa demostrada** | Parcial |
| #69 (PR) | Guitarras de Rock Band 4 | Integrado, con elección de subtipo. Hay que mantener el crédito a su autor | Hecho, sin verificar |
| #70 | GameSir G7 HE: se desconecta en Halo (Xbox original) | Revisión de los ganchos con los juegos de Xbox original. No hay log | Parcial |
| #71 | Flydigi Dunefox: conectado, pero no se lee | Mismo síntoma que el #38 y el #40, así que el parche de informes largos puede ayudar. No da VID:PID ni log | Parcial: faltan datos |
| #72 | ¿Va más rápido NetISO con Ethernet USB? | Es una pregunta. El Ethernet USB ya existía; la mejora con NetISO no está medida | Nada que hacer |
| #73 | Adaptador Bluetooth enchufado al encender: no se encuentra | Un puerto que no contesta se vuelve a ofrecer a la consola una vez, en lugar de fiarse de una identidad que puede ser de otro aparato | Hecho, sin verificar |

De los cerrados, en el #31 y el #46 el último mensaje de la persona decía que seguía fallando en la 4.x. La 6.0 cambia esa parte, sin probar.

# 5. Lo que sigue pendiente

- **Probar todo en consola**, incluido el Wi-Fi: ningún adaptador se ha probado nunca en una 360.
- **Faltan datos de los usuarios** en #34, #51, #65 y #71 (log o identificador del mando).
- **Sin causa demostrada:** #59, #67 y #68.
- **Cloud:** al terminar hay que apagar la consola del todo. Volver al menú puede acabar en luz roja; no está resuelto.
- **La contraseña del Wi-Fi** se guarda en la consola sin cifrar.
- **En GitHub** solo se ha reabierto el #38. No se ha publicado ni comentado nada. Los borradores de respuesta están en `docs\RESPUESTAS_ISSUES_v6.md`.

# 6. El paquete

- **Para probar en la consola:** `PRUEBA_v6.0_FINAL_XBOX360` (`PRUEBA_v6.0_XBOX360` es igual).
- **Para publicar algún día:** `dist\v6.0.0`, ya firmado.

| Comprobación | Resultado |
|---|---|
| RGH/JTAG, XeUnshackle, Peer Pressure y Manager | Compilan |
| Pruebas del plugin y del Manager | 107 grupos, 0 fallos |
| Pruebas del instalador de Windows | 3336 comprobaciones, 0 fallos |
| Paquete y carpetas de prueba | 0 fallos en las tres |
| Firma | Válida |
| Consola | **Sin probar** |

El código está guardado en commits locales, sin subir.
