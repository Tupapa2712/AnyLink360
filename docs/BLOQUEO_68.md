# Bloqueo en sesiones largas (issue #68)

Estado: **corregido en el código, sin verificar en consola.** No hay prueba de cuál de estos fallos, si alguno, causó el corte del autor.

Lo que dice su log: un arranque se corta a los 37 minutos, en reposo en Aurora y sin ningún error antes. Otro arranque con los mismos componentes duró unas 4 horas. En el que se corta no hay ninguna recuperación HCI, así que ese fallo (punto 1) no explica ese corte por sí solo. Un log que termina de golpe tampoco distingue un bloqueo de un apagado; por eso se añadió el diagnóstico `[SALUD]`.

"Antes" es el commit `97b499d` y "ahora" es esta fase; las líneas son de cada uno. Donde no se dice archivo, es `src\usb_bt_driver.cpp`.

## Quién ejecuta qué

- **USBD**: sus avisos de fin de transferencia corren en un DPC, en la CPU 2 (IRQL 2). No tiene cerrojos propios: lo serializa el DPC en el que corre.
- **Worker Bluetooth**: hilo en la CPU 5. Comparte con USBD la cola de llamadas, los anillos de recepción y las banderas `armed`.
- **Resto de hilos**: principal (CPU 4), mandos USB (CPU 3), Ethernet, AmpJack y su panel, Wi-Fi y registro.
- En un DPC, o con un spinlock tomado, no se puede dormir, esperar, tocar el disco, reservar memoria ni entrar en una sección crítica.

## Tabla de hallazgos

### Parte 2 de la guía

| # | Punto | Veredicto | Dónde | Consecuencia posible |
|---|---|---|---|---|
| 1 | La recuperación HCI borra memoria en uso | **Confirmado, corregido** | antes 3936-3947; ahora `ResetBtRxSafely` 3866, `RecoverHciOnceInner` 3888 | El worker ponía a cero los reensambladores mientras el DPC copiaba. La resta de longitudes podía quedar negativa y desplazar hasta 64 KB de memoria vecina |
| 2 | Cada reconexión pone a cero los paquetes en vuelo de todos | **Confirmado, corregido** | antes `bt_stack.cpp` 297, 1545 y 2590; ahora `acl_credits.h` y `bt_stack.cpp` 1089 | Se envía más de lo que admite el adaptador, o los demás enlaces se quedan sin turno. Es un fallo del adaptador, no una corrupción de la consola |
| 3 | La cola de llamadas a USBD pisa una entrada | **La sobrescritura, casi inalcanzable; lo de alrededor, confirmado y corregido** | antes 1463-1477; ahora `usbd_call_ring.h` y `PostBtUsbdCall` 1392 | La entrada se libera antes de avanzar la cola, así que no se pudo reproducir. Sí había dos fallos reales: con la cola llena la llamada se perdía en silencio y se dormía dentro de un DPC |
| 4 | Modo directo si el kernel no es 17559 | **Confirmado, corregido** | antes 1425-1433 y `xw_plugin.c` 2375; ahora 1337, 1379 y `xw_plugin.c` 2386 | Dos CPU dentro de USBD a la vez. La consola de un log de campo tenía el kernel 16747 |
| 5 | AmpJack a prioridad 20 | **Aplica solo con audio de auricular** | `ampjack_bridge.cpp` 303 y 327 | En reposo va a 9. La prioridad no se tocó; sin mandos inalámbricos ahora descansa 10 ms en vez de 2 |
| 6 | El panel dibuja en la memoria del juego | **El riesgo sigue, sin cambios; el gasto de CPU, corregido** | `hud_360.c` 924 y 2143 | Solo dibuja si se ve. Oculto, se despertaba cada 2 ms; ahora con cada imagen del juego o cada 100 ms |
| 7 | Log con disco en cada línea | **Confirmado, corregido** | antes `logger.cpp` 297-330; ahora 402, 434 y `log_core.h` | Un USB lento paraba a cualquier hilo que registrara algo. El archivo crecía sin tope durante la sesión |
| 8 | Búferes de DMA dentro del plugin | **Cierto; que falle es hipótesis, sin tocar** | 440-442 y `usb_audio.cpp` 307 | Es memoria del plugin, siempre residente. No se pudo demostrar que moverla sea más seguro |
| 9 | Ganchos de voz: `rs_push` con tasa 0 | **Inalcanzable hoy; guarda añadida** | `voice_priv.h` 204 y `team_360.c` 1433 | Sería un bucle infinito con un spinlock tomado; las comprobaciones de formato ya lo impedían |
| 10 | Peticiones de control sin cerrojo | **Confirmado, corregido** | ahora 4974 y 5048 | La misma transferencia de control encolada dos veces |

### Parte 3 de la guía

| Punto | Veredicto | Dónde |
|---|---|---|
| Búferes de AmpJack en el pool general | Cierto; que falle es hipótesis, sin tocar | `platform_360.c` 332, 452 y 813; `xa_plugin.c` 233; `xw_plugin.c` 2310 |
| Una reserva por cada mensaje al receptor inalámbrico | Confirmado, corregido: se reutilizan hasta 8 bloques | `mt76.c` 59-95 |
| Una reserva por mensaje troceado de mando | Cierto, sin tocar: es ocasional y se libera | `gip.c` 202 |
| Pérdida de 4 KB al reescanear el USB | No aplica: se hace una vez por arranque | `xw_plugin.c` 2089-2128 |
| Log sin límite | Confirmado, corregido (punto 7) | `log_core.h` |
| Reservas tardías | Cierto, sin tocar: la de `dongle.c` 382 ocurre una vez, y las de volcado solo con esa opción de desarrollo | `team_360.c` 1359, `xw_plugin.c` 1633 |
| Firmware leído al enchufar | Cierto, sin tocar: reserva temporal en un hilo | `xa_plugin.c` 663 |
| Hilos que se despiertan mucho | Confirmado, reducido (puntos 5 y 6) | `hud_360.c` 2155, `ampjack_bridge.cpp` 327 |
| Memoria cada 5 minutos en el log | Añadido | `health.cpp` 48 y 185 |

### Encontrados en esta revisión

| Punto | Veredicto | Dónde | Consecuencia posible |
|---|---|---|---|
| Los avisos de USB marcan "libre" antes de leer el búfer | **Confirmado; el riesgo real solo estaba en modo directo. Corregido** | ahora 1965, 2047 y 2365 | El worker podía rearmar y borrar el búfer a medio leer. En `usb_hid.cpp` ya estaba protegido |
| El aviso de paquetes completados se leía mal con varios enlaces | **Confirmado, corregido** | antes `bt_stack.cpp` 1293; ahora 1089 | Va por pares (enlace, cuenta), no en dos listas. La cuenta se descuadraba con dos mandos o más |
| Un crédito se perdía si fallaba el envío por USB | **Confirmado, corregido** | ahora 2047 y 5639 | El enlace acababa sin poder enviar |
| Enlace de audio abierto y olvidado tras un intento fallido | **Confirmado, corregido** | `bt_stack.cpp` 591 | El adaptador se quedaba con una conexión que nadie cerraba |
| Escribir en el log desde un DPC | **Confirmado, corregido** | antes 2578; ahora 2532 y 7796 | Disco y sección crítica en un DPC: puede bloquear la consola al retirar el adaptador |
| Buscar un módulo desde un DPC | **Confirmado, corregido** | `CUsbEnet.cpp` 1875-1879 | Solo en la recuperación del USB Ethernet |
| Dormir dentro de un DPC con la cola llena | **Confirmado, corregido** | ahora 1392 | Ver punto 3 |
| Esperas de 2^31 microsegundos | **No aplica** | — | Las esperas del kernel son de 64 bits y las restas de reloj aguantan la vuelta |
| `kCtxBase` = 0x10000005 | **Correcto, sin tocar** | `xinput_virtual.cpp` 54 | Valor elegido por compatibilidad |
| Reconexión a un aparato apagado | **Ya resuelto** | `bt_audio_reconnect_policy.h` 23 | Espera 30, 60, 180 y 600 s; ahora con prueba |
| Ganchos de XInput, voz, vídeo, red y avisos de los drivers Wi-Fi | **Sin rutas prohibidas** | `test_dpc_paths` | — |
| Espera sin límite en Ethernet | **Confirmado, corregido (X12d)** | `UsbEnetUserControl.inl` | Solo si un programa pide leer registros del adaptador; no se ha visto en juegos. Ahora espera 2 s como máximo y, si la transferencia sigue en marcha, la siguiente petición recibe "ocupado" |
| El adaptador Bluetooth retirado a mitad de su arranque no se cerraba nunca | **Confirmado, corregido (X12d)** | `bt_remove.h` 20 y 55 | El USB se queda esperando la respuesta del plugin |

## Qué se cambió y por qué

- **Recuperación HCI.** Cancela las salidas y espera a que terminen. La recepción la limpia el propio DPC de USBD, donde no puede haber una copia a medias. Si no se puede parar, no toca nada y reintenta.
- **Cuenta de paquetes por enlace.** Cerrar un enlace solo devuelve los suyos. Si falta un aviso, se recupera a los 1,2 s cuando hay indicios de pérdida, o a los 21 s si no los hay.
- **Cola de USBD.** Una llamada que no cabe devuelve error y quien la pidió libera su estado. Cerrar un dispositivo insiste más tiempo.
- **Kernels distintos de 17559.** También pasan por un DPC, en la CPU donde se ven llegar los avisos de USB.
- **Registro.** Un hilo propio escribe por lotes. El archivo se archiva al pasar de 256 KB y, tras 4 MB en una sesión, solo entran errores y latidos.
- **Memoria.** 82 KB de recepción Bluetooth salen de la imagen del plugin. Se reservan una vez, antes de registrar el driver, y no se liberan, para que ningún aviso tardío los encuentre desaparecidos.

## Diagnóstico nuevo

En `AnyLink360.log`:

- `[SALUD] t=... min memoria libreKB titulo=... sistema=... poolSistemaKB=... | ms sin latir: ...` al minuto y después cada 5 minutos.
- `[SALUD] El hilo X lleva N s sin latir; estaba en '...'` si un hilo calla más de 20 s.
- En el arranque siguiente, una de estas:
  - `[SALUD] Sesion anterior: apagado ordenado a los ...`
  - `[SALUD] Sesion anterior SIN apagado ordenado: ... El primer hilo en callar fue X, ... en '...'`
  - `[SALUD] Sesion anterior SIN apagado ordenado: ... con todos los ...`, es decir, todos los hilos latían en el último estado guardado.

El estado se guarda en `AnyLink360.estado` (1 KB, dos copias) junto al log, cada 30 s y cuando un hilo calla. Nunca en la memoria interna.

Límites:

- Si se congela todo a la vez, el estado puede tener hasta 30 s, y las líneas aún en memoria se pierden.
- Si al arrancar sale `Aviso de apagado del sistema no disponible`, un apagado normal también aparecerá como "SIN apagado ordenado".
- Quitar la corriente o apagar manteniendo el botón puede contar como corte.

## Qué queda como hipótesis

- Que alguno de estos fallos causara el corte de los 37 minutos.
- Que los búferes de USB del plugin o del pool general den problemas de DMA.
- Que el panel, al dibujar sobre memoria que el juego ya reutilizó, congele la imagen.
- Que el aviso de apagado y la CPU de USBD en kernels distintos de 17559 funcionen como se espera.
- Que la causa esté fuera de AnyLink: Aurora, otro plugin, temperatura o alimentación.

## Pruebas A/B en la consola

Cambia una sola cosa cada vez. Los ajustes van en `config.ini`; reinicia después. Tras un corte, enciende, espera un minuto y copia `AnyLink360.log`, `AnyLink360.log.old` y `AnyLink360.estado`.

| Prueba | Ajuste | Tiempo | Qué mirar |
|---|---|---|---|
| 0. Apagado normal | Ninguno | 5 min y apagar desde el menú | En el arranque siguiente, `apagado ordenado`. Si no sale, las demás pruebas no distinguen apagado de corte |
| 1. Uso normal | El tuyo de siempre | 2 h o más en Aurora; otro día, 2 h en un juego | `[SALUD]` cada 5 min. `sistema` no debe bajar sin parar |
| 2. Sin reconexión de audio | `auto_reconnect=0` | El doble de lo que tardó el corte | Si solo se corta con `1`, buscar `[BT-RECOVER]` y `Recuperacion de creditos ACL` |
| 3. Sin audio Bluetooth | `bt_audio_enabled=0` | Igual | Igual |
| 4. Sin Ethernet USB | `usb_eth_enabled=0` y adaptador fuera | Igual | Si deja de cortarse, enviar las líneas `[ENET]` |
| 5. Sin receptor inalámbrico ni mandos por cable | Desenchufados | Igual | Si deja de cortarse, enviar las líneas `xw:` y `xa:` |
| 6. Sin AnyLink | Quitar `plugin1` de `launch.ini` | Igual | Si también se corta, la causa no es AnyLink |

Con un corte al azar, una sola sesión sin fallo no demuestra nada: repite al menos tres veces la combinación que parezca buena.
