# Auditoría del código de terceros (Extra X12d)

Fecha: 25/12/2026. Código de partida: `1288749`. Originales leídos en sus repositorios (solo lectura).

**Nada de esto está probado en consola.** Cada hallazgo lleva una marca:

- **Demostrado**: se ve en el código, o una prueba en PC falla con el código anterior y pasa con el nuevo.
- **Probable**: el razonamiento es sólido, pero falta verlo en la consola.
- **Sin verificar**: solo se puede saber en la consola.

## Resumen

| # | Qué fallaba | Origen | Marca | Prueba |
|---|---|---|---|---|
| 1 | Una lectura o escritura de registro del Ethernet USB podía esperar para siempre | CUsbEnet, NetUsb360 | Demostrado, corregido | `test_enet_user_control`: 16 fallos antes, 0 ahora |
| 2 | Una entrada USB que falla sin parar se reenviaba sin límite desde el aviso de USB (mandos Xbox One por cable y receptor inalámbrico) | AmpJack | Demostrado, corregido | `test_aj_usb_io`: 6 antes, 0 ahora |
| 3 | El mismo bloque de salida USB se podía enviar dos veces al pasar de envío asíncrono a síncrono | AmpJack | Demostrado, corregido | la misma |
| 4 | Al cerrar, AmpJack liberaba memoria que un hilo o una transferencia aún podía usar | AmpJack y nuestro puente | Demostrado por lectura, corregido | parte en `test_aj_usb_io`; el resto, sin prueba automática |
| 5 | Cinco correcciones posteriores del receptor inalámbrico que faltaban | dlundqvist/xone | Demostrado, traídas | `test_xone_fixes`: 32 antes, 0 ahora |
| 6 | La orden de inicio de un mando Bluetooth se perdía si no había sitio para enviarla | Propio; idea vista en Blue360 | Demostrado, corregido | `test_bt_handshake`: 5 antes, 0 ahora |
| 7 | Botones cambiados en ShanWan `2563:0575` y en 21 mandos con cable para Switch | Propio; datos de Blue360 y SDL | Demostrado, corregido | `test_pad_layouts`: 350 antes, 0 ahora |
| 8 | Al quitar el adaptador Bluetooth mientras arrancaba o se recuperaba, el cierre podía no empezar nunca. Y un mando LE quedaba "conectado", con su último botón pulsado | Propio | Demostrado, corregido | `test_bt_remove`: fallaba en casi todas las etapas y repetía el aviso final; ahora 3.998 comprobaciones, 0 fallos |
| 9 | Si el juego leía un mando justo mientras se actualizaba, recibía "desconectado" | Propio | Demostrado en PC, corregido | `test_pad_snapshot`: 3 fallos antes, 0 ahora |
| 10 | Un registro TLS con longitud incorrecta llegaba al descifrado (Manager) | BearSSL | Demostrado, traída | `test_bearssl_cbc`: 4 antes, 0 ahora |

El 1 solo ocurre si un programa pide leer registros del adaptador. El 10 exige un atacante en la red y un cifrado que GitHub no usa.

## Las cuatro preguntas de esta fase

### 1. Quitar el adaptador Bluetooth con un mando conectado — **parcial**

Corregido lo que depende de AnyLink. Queda un posible bloqueo dentro del kernel que solo se puede ver en consola.

| Paso | Dónde | Resultado |
|---|---|---|
| Aviso de retirada (DPC) | `usb_bt_driver.cpp:4597` | Solo marca la retirada: sin esperas, disco ni memoria (`test_dpc_paths`) |
| Transferencias en marcha | `usb_bt_driver.cpp`, avisos de lectura y escritura | No se rearman durante la retirada; un aviso de un adaptador anterior se ignora |
| El hilo Bluetooth se entera | `bt_remove.h:20` | **Corregido.** Si terminaba de arrancar o de recuperar el adaptador justo entonces, escribía su etapa encima, nadie cerraba nada y el USB esperaba para siempre |
| Pedir el cierre | `bt_remove.h:55` | **Corregido.** Con la cola llena, la petición se perdía y no se repetía |
| Mandos Bluetooth clásicos | `bt_remove.h:11` | Ya se vaciaban |
| Mando LE | `bt_remove.h:11` | **Corregido.** Seguía "listo": el juego veía su último estado, y `BleHogp_StartConnect` no deja conectar otro mando mientras el anterior figure conectado |
| Cerrar extremos y avisar al USB | `bt_remove.h:61` | Uno a uno y una sola vez. **Corregido:** si el aviso final fallaba, se repetía |
| Desligar los mandos virtuales | `xinput_virtual.cpp:1325` y `1022` | Lo hace el hilo principal en su siguiente vuelta, al ver que el mando ya no está |

`test_bt_remove` compila este código y retira el adaptador en cada etapa, con 0, 1 y 4 mandos clásicos y con y sin mando LE.

Lo que queda:

- **Sin verificar.** Blue360 anotó que, con un enlace Bluetooth activo, la consola se congela *antes* de que llegue ningún aviso al plugin, incluso sin mando virtual. Si es así, está en el kernel y ningún cambio nuestro de los anteriores lo evita. No se sabe si le pasa a AnyLink. Hasta probarlo: apagar los mandos antes de sacar el adaptador.
- El orden entre desligar el mando virtual y terminar el cierre USB no está garantizado. Invertirlo obligaría al USB a esperar a otro hilo; no hay prueba de que sea mejor. Sin tocar.
- En la pausa al salir de Cloud (`usb_bt_driver.cpp:7962`) el cierre se retrasa hasta que acaba. No se pierde.

**Enchufar un mando USB con uno Bluetooth encendido** (`c876736` de Blue360): **pendiente de consola**. Blue360 vio que se congela al reclamar el mando USB, aunque luego no lo use, y lo evitó dejando de reclamarlo. Eso quita una función y la causa sigue abierta en su propio proyecto, así que no se copió. AnyLink reclama el mando en `usb_hid.cpp` sin mirar el Bluetooth. Es la segunda prueba más importante para la consola.

### 2. Issues #67 y #70 — **parcial**

Ninguna causa está demostrada: no hay registro de ninguno de los dos.

**#67, la consola se reinicia al entrar en un juego con audio (5.3.1).** El mensaje no dice qué tipo de audio.

| Ruta | Dónde | Estado |
|---|---|---|
| Captura del sonido del juego | `audio_capture.cpp:151` | Sin esperas, disco ni memoria. No se encontró ningún fallo |
| Audio Bluetooth: la recuperación borraba memoria en uso | `ResetBtRxSafely`, `usb_bt_driver.cpp` | Corregido en X12a. Podía dañar memoria vecina |
| Dos CPU a la vez dentro del USB si el kernel no es 17559 | `PostBtUsbdCall`, `usb_bt_driver.cpp:1396` | Corregido en X12a |
| Auricular en el mando: bloque enviado dos veces y memoria liberada en uso | `platform_360.c`, `xw_plugin.c` | Corregido ahora (2, 3 y 4) |
| Ganchos de voz con frecuencia 0 | `voice_priv.h` | Guarda añadida en X12a |
| Ganchos de voz y de imagen, puestos instrucción a instrucción | `voice_360.c:820`, `hud_360.c:1740` | Sin corregir: probable, muy poco frecuente |
| Panel sobre la memoria del juego | `hud_360.c` | Sin corregir: sin verificar |
| Audio USB: búferes dentro del plugin | `usb_audio.cpp:307` | Sin corregir: ver el punto 4 |

**#70, un GameSir G7 HE se desconecta en Halo de la Xbox original, con la luz encendida.**

| Ruta | Dónde | Estado |
|---|---|---|
| Lectura a medias contada como "desconectado" | `pad_snapshot.h:18`, usado en `ampjack_bridge.cpp:1132`, `usb_hid.cpp:1582` y `bt_hid.cpp:1283` | **Corregido ahora** (9). Encaja con lo descrito: los juegos clásicos leen por el kernel (`xinput_virtual.cpp:415`), que devolvía "no conectado" sin que el mando se hubiera ido. **Probable**, no demostrado |
| Entrada USB que falla y se reenvía sin límite | `xw_plugin.c:679` | Corregido ahora (2) |
| Entrada USB que deja de llegar sin error | `xw_plugin.c` | Sin corregir: el mando quedaría quieto, no desconectado. Hace falta un registro |
| Identificador del mando virtual | `xinput_virtual.cpp:54` | Es el que reconoce el emulador. Sin tocar |

### 3. BT360 frente a Blue360 — **hecho**

La tabla está más abajo, en "De BT360 a Blue360".

### 4. Memoria de las transferencias USB — **no se cambió; pendiente de demostrar**

- **Receptor inalámbrico y mandos por cable**: pool general, en `xa_plugin.c:233`, `platform_360.c:479` y `xw_plugin.c:2319`. Si la reserva falla, no arrancan y se avisa en el registro.
- **Audio USB**: dentro del plugin, en `usb_audio.cpp:307` y `308`. No puede faltar, porque se carga con él.

No se pudo demostrar que la memoria física sea más segura. Las dos de ahora están siempre residentes y funcionan en consolas reales; la física añade una reserva grande y contigua que puede fallar después de muchas horas, y hoy el audio USB no tiene ese fallo. Para cambiarlo falta saber, en consola:

1. Si alguna transferencia llega dañada con la memoria actual. No hay ningún informe que lo indique.
2. Con qué protección de caché espera el controlador USB esa memoria. Con la equivocada, los datos sí se dañarían.
3. Que los datos en memoria física sobreviven al cambio de juego con la misma reserva.

Si algún día se hace: reservar una vez, antes de registrar el driver, no liberarla nunca con transferencias vivas y conservar la memoria actual si la reserva falla.

## Fichas

"Tomada" es la versión de la que parte nuestra copia. "Revisado" es el último commit que se comparó.

### AmpJack — Roasted-Codes, GPL-3.0-or-later

- **Tomada**: sin commit anotado. **Revisado**: `b83cf65`. Sus dos commits siguientes al código son solo documentación.
- **Qué**: `src/ampjack/`, casi entero. Adaptado para compilar con MSVC, compartir el USB con el resto de AnyLink y arrancar desde `src/ampjack_bridge.cpp`.
- **Corregido**: 2, 3 y 4. Tras 8 errores seguidos, una entrada se aparca y se vuelve a armar cada 250 ms (`xbox360/in_park.h`). `xa_usb_out_async(0)` espera a que el USB suelte el bloque. El cierre espera 3 s y, si algo sigue vivo, no libera esa memoria.
- **Riesgos que quedan**
  - `post_fn` espera de 1 ms en 1 ms si su cola se llena. Hoy no hay ruta demostrada que la deje llena. Sin tocar.
  - `drain_busy` no es atómico: se escribe y se lee en el mismo hilo. Sin tocar.
  - `xa_usb_bulk_out` pierde el paquete sin avisar si la cola está llena. Es audio o vibración: se nota, no cuelga.
  - Hilo a prioridad 20: solo con audio en marcha; en reposo, 9. Bajarla puede cortar el audio y no hay prueba de que cause bloqueos. Sin tocar.
  - Panel que dibuja sobre memoria del juego: **sin verificar**. Solo escribe cuando se ve. No hay una forma segura demostrada de evitarlo. Sin tocar.
  - Búferes USB en el pool general: ver el punto 4 de arriba.

### Xbox360-Series-Controllers-Native — Jacckii, GPL-3.0

- **Revisado**: `7e533d7`. Es la base de AmpJack; no hay copia directa.
- `f82c268` (el noveno argumento de `NtCreateFile`): **ya está**. AmpJack usa `xa_kcall9` (`file_360.c:245`); el resto del plugin se compila con el compilador de la consola, que lo pasa donde el kernel lo lee.

### xone — medusalix y dlundqvist, GPL-2.0-or-later en los archivos portados

- **Tomada**: a través de AmpJack. **Revisado**: `a8da16a` (dlundqvist) y `3484f60` (medusalix).
- **Qué**: `src/ampjack/core/`: protocolo de los mandos (`gip.c`) y receptor (`dongle.c`, `mt76.c`).
- **Traídas ahora** (5): `a9a3aea`, solo se atienden asociaciones dirigidas a nuestro receptor; `a12acfd`, se ignoran durante 1 s tras encender la radio; `b41bd89`, un fallo del LED no aborta el arranque; `3e0be1e`, se borran las claves antiguas (aquí, 25 escrituras de registro); `3c2073b` en parte, una lectura fallida ya no se confunde con "registro a cero".
- **Ya cubiertas**: `f55164b` y la validación de confirmaciones de `gip.c`.
- **No traídas**
  - `3b59a59` y `5d3b642`: esperar la respuesta de cada orden del receptor. Su autor vio 3 fallos en 12 arranques en frío. **Probable** que nos afecte, pero cambia toda la secuencia y sin un receptor real no se puede comprobar. **Primera candidata cuando haya consola.**
  - `d116693`, `6d84c87` y el resto de `3c2073b`: recarga completa tras reinicio en caliente. AnyLink reinicia el receptor de otra forma y espera 500 ms. Sin verificar.
  - `fcfc63c`: soltar a los 30 s un mando que no llega a presentarse. Mejora, no bloqueo.
  - `0049a28`, `0a7db76`, `3c5e719`, `7ce3a92`, `8b3f538`, `19b5451`, `47f89d4`, `77c3f6b`, `ff31585`: propias de Linux o de algo que AnyLink no usa.

### mt76 (definiciones del receptor), GPL-2.0-or-later

`src/ampjack/core/mt76_defs.h`. Son constantes. Sin correcciones pendientes.

### rtw88, BSD-3-Clause

- `src/wifi/rtw88/`; commit y adaptaciones en `docs/wifi/RTW88.md`. Clon revisado: `f1dd7c3`, el que se usó. Sin diferencias posteriores en el clon.
- Orden de bytes, tamaños y límites: los comprueba `test_wifi_rtw88` contra las tablas originales. Radio real: **sin verificar**.

### mt76 (Wi-Fi), BSD-3-Clause-Clear

- `src/wifi/mt76/`, de `ddead0a725de`, que es también el último del clon. `test_wifi_mt76` repite el arranque completo y sus cortes. Radio real: **sin verificar**.

### Guitarras RB4 — NinjaStyle82, PR #69

Portado y ampliado en fases anteriores. Solo lee informes. Sin riesgos nuevos.

### micro-ecc — Kenneth MacKay, BSD-2-Clause

- **Tomada**: `uECC.c` es idéntico a `a24112d` (12/11/2024). **Revisado**: `13d27b5`.
- El original tiene unos 60 commits posteriores. Casi todos son de ensamblador de otras CPU, de curvas que no usamos o de opciones nuevas.
- `4121467` (comprobar la clave pública dentro de la función): **cubierto**; `gip.c:443` la comprueba antes y WPA3 usa su propia validación.
- `42868d9` (verificación ECDSA): no aplica, no verificamos firmas con esta biblioteca.
- `8651cff` (alineación): solo afecta con `uECC_VLI_NATIVE_LITTLE_ENDIAN`, que no se activa.

### hiddriver360 — EinTim23, GPL-3.0

- **Qué**: estructuras de USB (`src/ampjack/xbox360/usbd.h`) y la vía hacia XInput. **Revisado**: `6159866`.
- `1b57943` (número de interfaz al pedir el descriptor): **ya está**, `usb_hid.cpp` usa `s.ifNum`.
- `de92f8b` (menos pila): no aplica, no copiamos ese lector. La medida propia está en "Pila".
- `1d5dde6` (doble registro al apagar): no aplica, AnyLink no reinicia el driver USB del kernel.
- `62ea8aa` (vibración sin error en Fable): **ya está**, `Hook_XamInputSetState` contesta por el mando virtual.
- Riesgo: son estructuras de kernel 17559. `test_usbd_cfglen` y las comprobaciones de versión limitan el alcance.

### X360Remap — HB-Agadir, GPL-3.0; datos de Xenia Mousehook, BSD-3-Clause

- `src/mousehook/`. **Revisado**: `28db02d` (1.4.3). La tabla de cámaras es la misma más una línea compartida (Rogue Warrior). `camera_learn` difiere en 42 líneas, adaptaciones al plugin.
- Escribe en memoria del juego, solo con direcciones validadas y con la función activada por el usuario. **Sin verificar** en cada juego.
- La tabla (16.896 bytes) ya no ocupa sitio en la imagen: ver "Sitio en la imagen".

### CUsbEnet y NetUsb360 — proferabg y marcusisdahl, GPL-2.0-only

- `src/usb_enet/`. **Tomada**: NetUsb360, con todo hasta `d87647d` (el último revisado). CUsbEnet: `6b29507`.
- **Corregido**: 1. La espera (`UsbEnetUserControl.inl`) tiene un máximo de 2 s, sale si se retira el adaptador y no da por buena una lectura que no llegó.
- `bb66590` y `3bcd731` (saltos en memoria de datos, caché de instrucciones): **ya cubiertos**; los saltos están en código y se invalida la caché.
- **Queda**: `NicDetachUser` (~2646) espera sin límite a que termine un aviso en curso. Salir antes liberaría memoria en uso, que es peor. Haría falta rediseñar quién es el dueño de ese usuario. Sin tocar.
- **Licencia**: GPL-2.0-only no es compatible con el GPL-3.0 del resto del plugin. Bloquea la publicación (`docs/LICENCIAS_v6.md`).
- `net_bridge*` y `nic_arbiter*` siguen sin contener código de estos proyectos.

### xkelib — [cOz], MIT

Declaraciones de kernel y XAM. Sin código que se ejecute. Sin riesgos nuevos.

### UsbdSecPatch — InvoxiPlayGames, MIT

- `src/xbox_hooks.cpp`. **Revisado**: `a9c7b9b`. Los commits posteriores a la idea original añaden kernels antiguos (1888 a 15574) y el de desarrollo.
- AnyLink busca la función por su número de exportación, comprueba los bytes, invalida la caché y sabe deshacerlo. El original no hace lo último.
- **Diferencia a propósito**: el original también cambia `WgcAddDevice` (0x800F98E0). AnyLink lo quitó porque causaba E71. Volver a ponerlo con comprobación de bytes es posible, pero solo la consola diría si ayuda. Sin tocar.

### XInputCapsPatch — dispew, MIT

`235ea01`, su única versión. AnyLink cambia las mismas dos instrucciones, comprobando antes los bytes, y además invalida la caché de instrucciones, que el original no hace. Nada que traer.

### XboxTLS — Jakob Rangel, MIT

`dc0cc21`. `4e44632` (más certificados raíz): **ya está**, `MAX_ANCHORS 255`. AnyLink añade tiempos máximos y cancelación.

### BearSSL — Thomas Pornin, MIT

- **Revisado**: `7bea48e`. Nuestra copia es anterior.
- `7bea48e`: **traída** (10). `manual_build_manager.bat` enlaza el archivo corregido por delante de `xboxtls_xbox.lib`, que esta fase no podía regenerar. Al rehacer la `.lib` con `manual_build_xboxtls.bat`, esas líneas sobran.
- `3479195` (seguir leyendo un certificado tras un error): su autor dice que no afecta al uso normal de TLS. El Manager no usa esos dos lectores. Pendiente para cuando se rehaga la `.lib`.
- `6a691e6` y `3c04036`: ya están.

### QR Code generator 1.8.0 — Project Nayuki, MIT

`720f62b`, sin cambios. Lo posterior es de otros lenguajes o de texto japonés. Solo en el Manager.

### stb_image 2.34 — Sean Barrett, MIT o dominio público

Idéntica a la última revisada (`2186693`). Solo lee las imágenes que trae el propio Manager.

### SDL — zlib

- Tabla de tipos de mando (`src/pad_types_sdl.h`, de `903bb11`) y vibración de Switch (`src/rumble_hd.h`).
- El clon no tiene ese commit, así que no se pudo ver commit a commit qué cambió hasta `4bfd375`. **Pendiente**: repetir `scripts/gen_pad_types.py` con el SDL actual y comparar.

### Datos y firmware

- SADIE II, ZEFERENCE y los firmware de Realtek, MediaTek, Intel, Broadcom y AICSemi no se ejecutan en la consola: los usa el adaptador, o son números para el sonido. Origen y licencia, en `CREDITS.md`.
- Longitudes y cortes de los firmware: `test_bt_loaders`, `test_wifi_rtw88`, `test_wifi_mt76` y `test_bt_chipset_aic`.
- wireless-regdb y btmtk (ISC): tablas y datos, código propio.
- btusb, Linux, pploader, Peer Pressure, PlasticBand, x360db, hostap y las demás de "Compatibility and facts": sin código copiado.
- HG-ERIK: solo ideas. Nada tomado.

## Riesgos comunes de la consola

| Riesgo | Resultado | Marca |
|---|---|---|
| Caché de instrucciones | Todas las escrituras de código limpian e invalidan la caché (`FlushPowerPCCache`, `hud_360.c`, `guide_panel.cpp`) | Demostrado |
| Trampolines de cuatro instrucciones | Se escriben una a una: otra CPU podría ejecutar una mezcla durante un instante. Hacerlo en dos pasos con interrupciones cortadas puede bloquear la propia CPU. **No se tocó** | Probable, muy poco frecuente |
| Pila de hilos ajenos | Medida en el binario: ninguno de nuestros ganchos usa más de 272 bytes propios. Las funciones de más de 1 KB corren en hilos nuestros o del Manager | Demostrado |
| Avisos de USB (DPC) | `test_dpc_paths` sigue cada ruta: ni disco, ni memoria, ni esperas | Demostrado |
| Esperas sin límite | Corregida la del Ethernet. Queda `NicDetachUser` | Demostrado |
| Contadores que dan la vuelta | Las restas de reloj aguantan; se prueba con el reloj cerca del límite | Demostrado |
| Orden de bytes | Lecturas byte a byte en Bluetooth, USB y Wi-Fi | Demostrado en PC |
| Memoria física y caché de datos | Los búferes de USB están en memoria siempre residente. Si el pool general da problemas, solo lo dirá la consola | Sin verificar |

## Issues cruzados con cada componente

Ninguno se da por cerrado. Los que no aparecen no tocan código de terceros o no aportan datos nuevos.

| Issue | Componente | Qué cambia | Qué falta |
|---|---|---|---|
| #59, cuelgue con RTL8153 dentro de un hub | CUsbEnet, NetUsb360 | Espera con límite; los errores repetidos ya se aparcaban | Su registro con esta versión. La causa no está demostrada |
| #67, reinicio al usar audio | AmpJack | 2, 3 y 4 tocan el audio de auricular. Detalle, arriba | Registro y tipo de audio |
| #68, corte tras un rato de juego | Varios | 2 a 6, 8 y 9. Lo demás, en `docs/BLOQUEO_68.md` | Prueba larga en consola |
| #70, GameSir G7 HE se desconecta en Halo de la Xbox original | AmpJack, xone y el contexto de XInput | 9 y 2. Detalle, arriba | Registro. Ver también `docs/VARIANTES.md`, apartado 10 |
| #45, botones mezclados (FANTECH WGP12) | Tabla propia | 7: el orden de `2563:0575` estaba mal | Que lo pruebe quien lo comunicó, en modo PC |
| #37 y #44, mandos por cable que se cuelgan o se desconectan | hiddriver360 (estructuras), código propio | Nada nuevo; el límite de errores y el cierre seguro ya estaban | Consola |
| #35, DualShock 4 por Bluetooth | Código propio | 6 | Consola |
| #10, #39 y #41, UsbdSecPatch en NAND | UsbdSecPatch | Nada nuevo; se detecta si ya está aplicado | — |
| #14, conflicto con el Wi-Fi de la consola | Origen BT360 | Ver abajo | Consola |

## De BT360 a Blue360

Blue360 (Juan Sebastian Rodriguez Casas, MIT; revisado `56f68b9`) nació de BT360, el proyecto anterior de Tupapa2712. Se leyó como fuente de ideas. **No se ha copiado código suyo, ni nada de su `third_party/btstack`.** Se tomaron datos de prueba y una idea, con su crédito.

| Commit | Qué arregla | AnyLink |
|---|---|---|
| `49195b5` | Congelación al quitar un USB con un mando virtual; cambia el contexto a clase 6 | **No copiado.** `xinput_virtual.cpp:54` usa `0x10000005` porque el emulador de Xbox original no ve otros. Blue360 anotó después que con un mando en uso seguía congelándose. Los mandos que se desconectan sí se desligan, al contrario que en BT360 (`xinput_virtual.cpp:1022`). Sin verificar; prioridad en consola |
| `42c1a80` | Protege solo 5 funciones del kernel | **No lo necesita como tal**: es un ajuste del anterior. AnyLink engancha solo la 486 (`xinput_virtual.cpp:1140`) |
| `c876736` | No reclama un mando USB si hay uno Bluetooth activo | **No copiado**: quita una función y su autor no encontró la causa. Lo del límite de un enlace LE **lo tiene**: solo abre uno y trata el rechazo (`ble_hogp.cpp:955`) |
| `dc82516` | Cierre de USB sin transferencias en marcha, XInput para la consola, rearme de receptores | **Lo tiene** (viene de AnyLink): `AdvanceClose`, `usb_hid.cpp:1437`; `usb_filter.cpp:156`; límite de 64 bytes, `usb_hid.cpp:753`; aviso de XAM con puntero válido, `xinput_virtual.cpp:1597` |
| `4421606` | Repite el inicio de DS4 y DualSense; reinicia un adaptador atascado | **Le faltaba lo primero**: corregido (6), con código propio en `BtHid_Tick`. Lo segundo **lo tiene**: `BT-RECOVER`, `usb_bt_driver.cpp:8274` |
| `647c100` | Bandera de reinicio que se quedaba puesta | **No lo necesita**: es de BTstack, que AnyLink no usa |
| `dd4243d`, `6f47354` | No conecta audio mientras se pide el nombre de un aparato | **Casi cubierto**: buscar y conectar van en el mismo hilo, y la búsqueda cancela la petición antes de seguir (`usb_bt_driver.cpp` 6760 y 6797). Queda una ventana corta si otro aparato se conecta mientras se pide el nombre de uno ya enlazado. Sin verificar |
| `5ec3a68` | Identificador de audio leído del byte equivocado | **No lo necesita**: AnyLink lee byte a byte (`bt_stack.cpp` 2081 y 2187) |
| `a4149f7` | La orden de parar la vibración se perdía | **Lo tiene**: `test_rumble_radio` |
| `568f2e1` | Búsqueda LE rechazada que no se reiniciaba | **Lo tiene**: apaga la búsqueda antes de configurarla (`ble_link.cpp:70`) |
| `e13968c` | Enlace LE fijo a 15 ms para no cortar el audio | **Distinto**: AnyLink acepta de 7,5 a 15 ms. Cambiarlo añade retraso a quien no usa audio. Sin verificar |
| `a441829` | Longitud mala en el firmware de Realtek | **No lo necesita**: AnyLink no lee ese bloque; elige por versión y comprueba los límites |
| `5f62289` | Orden de botones de dos mandos USB | **Le faltaba**: corregido (7), y ampliado a todos los de Switch con cable de la tabla de SDL |

Los tres fallos graves de BT360:

- **Wi-Fi de la consola bloqueado** (#14): AnyLink solo reclama los adaptadores de su lista (`usb_filter.cpp`, `wifi_device_db.h`) y sus ganchos de red solo se ponen si se usa una red de AnyLink. Sin verificar con el adaptador oficial.
- **Anillo rojo en el arranque**: sin direcciones fijas sin comprobar, con arranque seguro tras dos intentos fallidos (`src/safe_boot.cpp`).
- **Puertos USB bloqueados**: el almacenamiento y los mandos oficiales no se reclaman; cada driver se retira al cerrar (`test_boot_undo`).

## Sitio en la imagen

Actualizado en X7M (26/12/2026). El detalle, con quién reserva cada bloque y por qué es seguro, está en `docs/extra/MEMORIA.md`.
Datos sin inicializar: 372 KB al principio, 347.572 bytes antes de X7M y 263.921 después.

| Dato | Bytes | ¿Se puede mover? |
|---|---|---|
| `g_ua` (`usb_audio`) | 54.016 | **Movidos** sus anillos y el descriptor (53.248); quedan unos 768 bytes, con los bloques de transferencia |
| `g_drv` (`usb_bt_driver`) | 49.280 | No demostrado. Lo tocan el aviso de conexión de USB, los ganchos y la IPC, también antes de iniciar |
| `g_slots` (`usb_hid`) | 31.232 | No demostrado. Contiene los bloques de transferencia y un cierre en cuarentena |
| `g_slots` (`bt_hid`) | 24.096 | No demostrado. Lo leen el mando virtual y la IPC desde otros hilos |
| `g_cams` (`mousehook`) | 16.896 | **Movido** en X12a |
| `g_isoDma`, `g_micDma` (`usb_audio`) | 12.288 y 8.192 | No: memoria de transferencia, con alineación especial |
| `g_cap` (`device_report`) | 10.512 | **Movido** en X13 |
| `g_seen`, `g_desc` (`device_report`) | 8.768 y 5.416 | **Movidos** en X7M; `g_dma` se queda: es de transferencia |
| `g_mecFrame` (`audio_capture`) | 8.192 | No: la usa el aviso de audio del sistema |
| `g_UsbEnet` | 7.880 | No demostrado. La red de la consola guarda punteros a él |
| `g_loader` (`aic_usb_boot`) | 7.636 | **Movido** en X7M: solo existe durante la carga |
| `g_profiles` (`dongle_ini`) | 6.848 | Se queda, sin la ruta que nadie leía (4.160 menos) |
| Lectura de `dongle.ini` | 4.096 | **Movida** en X12a |
| Textos del plugin (`lang`, solo lectura) | 38.396 | **Movidos** a UTF-8 en X7M, con un bloque por idioma usado |

Las dos de X12a suman 20.992 bytes. Por qué son seguras:

- `g_cams` solo la usa el hilo principal: al iniciar, al recargar y en cada vuelta del bucle. Todas las lecturas exigen que haya líneas cargadas. La libera el mismo hilo con el bucle terminado, y no en `StopAll()`, que puede venir de otro hilo tras un fallo.
- Sin memoria, la puntería directa queda apagada y el ratón mueve el stick; sin `dongle.ini`, valen los adaptadores conocidos.
- Prueba: `test_pool_tables` (con memoria, sin ella, recarga y doble cierre) y `test_boot_undo`.
