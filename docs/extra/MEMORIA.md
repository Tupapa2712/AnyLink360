# Memoria según lo conectado (X7M)

El plugin se carga entre `0x91D00000` y `0x91F00000`: imagen de menos de 2 MB. Lo que solo usa quien tiene un
adaptador concreto sale de la imagen y se pide cuando hace falta. **No hay causa demostrada de cuelgues por
memoria**: esto recupera sitio y evita abrir algo que no cabe. Nada está medido en consola.

## Qué se ha movido

| Dato | Antes, en la imagen | Ahora | Quién lo pide y cuándo |
|---|---|---|---|
| Anillo de salida de audio USB | 32.768 | 32 KB del sistema | hilo principal, al iniciar un dispositivo de audio |
| Anillo del micrófono USB | 16.384 | 16 KB del sistema | hilo principal, si el dispositivo tiene micrófono |
| Descriptor del audio USB | 4.096 | nada: usa el búfer de salida, aún parado | hilo principal |
| Dispositivos vistos (informe) | 8.768 | igual, del sistema | hilo principal, al arrancar |
| Descriptores del informe | 5.416 | igual, del sistema | hilo del Manager (IPC), con el primer informe |
| Cargador AIC8800 | 7.636 | 7,5 KB, solo mientras carga | hilo del cargador |
| Ruta en cada perfil de `dongle.ini` | 4.160 | quitada: nadie la leía | — |
| Textos en 7 idiomas (`.rdata`) | 38.396 | UTF-8 en la imagen y un bloque del idioma en uso | hilo principal |

El caso normal, sin audio USB ni AIC8800, gasta menos que antes: vuelve lo que ocupaban esos datos y solo se piden
la tabla de dispositivos vistos y los textos de un idioma (unos 8 KB).

## Por qué es seguro

Regla común (`src/once_buffer.h`):

- **Quién y dónde.** Solo se pide desde un hilo a IRQL 0. Ningún DPC, gancho ni callback pide memoria:
  `test_dpc_paths` recorre lo que llaman y falla si alguno llega a una reserva.
- **Publicación.** Se pide, se pone a cero, `lwsync` y se publica con una operación atómica. Quien lee hace una sola
  lectura del puntero, `lwsync`, y trabaja con esa copia. Si dos hilos piden a la vez queda un bloque y el otro se devuelve.
- **Nulo.** Se comprueba una vez, al entrar. No hay segunda lectura que pueda salir distinta.
- **Contenido.** A cero, como en `.bss`.
- **Desconectar.** No se libera nada (salvo el cargador AIC, abajo). Una transferencia que acaba tarde escribe en
  memoria que sigue siendo nuestra, y conectar mil veces no fragmenta: el bloque es el mismo.
- **Cerrar el plugin.** Tras `StopAll`, que desregistra el driver USB y para la captura, se retiran los punteros, se
  esperan 100 ms y se devuelve (`FreeKeptMemory`, `main.cpp`). Si el cierre viene de un fallo no se devuelve nada:
  otro hilo podría seguir vivo.
- **Arranque mínimo.** Sale por el mismo camino, y lo que no se llegó a pedir es nulo.

Por tabla:

- **Anillos de audio.** Los tocan el DPC de USB (salida y micrófono), la captura del sistema y la lectura del
  micrófono. `ready` y `micReady` se ponen a 1 después de publicar el bloque, y aun así cada uno mira el puntero. No
  son DMA: el DPC copia entre ellos y `g_isoDma`/`g_micDma`, que siguen fijos y alineados.
- **Descriptor en `g_isoDma`.** Se lee y se interpreta entero antes de abrir ningún endpoint de sonido, así que el
  búfer está libre. Cabe: 4.096 de 12.288 bytes. Si una lectura cancelada terminara tarde, ensuciaría un trozo de
  sonido, no memoria ajena.
- **Dispositivos vistos.** Los escribe `MatchDevice` (DPC). Se piden antes de registrar el driver, que es lo que
  hace posible el primer aviso.
- **Descriptores del informe.** Se piden antes de activar la captura y no se sueltan.
- **Cargador AIC.** Solo lo ve su hilo. Las transferencias apuntan a `g_ab.buf`, que sigue en la imagen, y se copia. Por
  eso es lo único que se libera al acabar, también si hay una excepción.
- **Textos.** El bloque de cada idioma usado se conserva: un texto ya entregado no se mueve. Cambiar por los siete
  idiomas sin reiniciar gasta como mucho unos 56 KB. `src/lang_texts.h` es la tabla que se edita; después hay que
  pasar `python scripts/gen_lang.py`, que genera `src/lang_utf8.inc`.
- **Textos comprimidos (v6.2).** Cada idioma va comprimido por separado en la imagen: 30.903 bytes en 14.026. Al elegirlo se piden
  unos 4 KB, se abre con `Lang_Unpack`, se pasa a UTF-16 y se devuelven. Si falta memoria o no sale entero, sigue el idioma anterior.

## Sin memoria

| Falla | Qué pasa |
|---|---|
| Anillo de audio | El dispositivo queda conectado sin sonido por USB, con un aviso; se reintenta cada 5 s |
| Anillo del micrófono | Suena, sin micrófono; queda en el log |
| Dispositivos vistos | El informe sale sin esa parte |
| Informe | No empieza; se puede volver a pedir |
| Cargador AIC | Reintenta cada 10 s sin gastar intentos de carga; tras 30, parado con su motivo |
| Textos al arrancar | Los avisos dicen "AnyLink 360" |
| Textos al cambiar de idioma | Sigue el idioma anterior en los avisos |

## Freno por memoria baja

Antes de abrir audio USB, Wi-Fi o Ethernet se mira que quepa lo que va a pedir más un margen. Si no cabe no se
abre, sale un aviso y el resto sigue.

- **Lo que pide** cada uno sale del código: audio 48 KB; Ethernet `PhysicalBufferSize` (unos 2,2 MB); Wi-Fi, sus búferes más el
  tamaño real de sus archivos de firmware.
- **El margen** es `mem_guard_kb` en `config.ini`: 128 por defecto, de 0 a 1024, y 0 lo apaga. **No es una medida de consola.** Es
  prudente: dos copias de 16 KB al guardar ajustes, un informe de dispositivo, el teclado de un perfil y sitio para el kernel.
- **Para no dejar a nadie sin función:** si el contador del kernel dice que no llega, se prueba a reservar de verdad esa cantidad y se
  devuelve. Solo se frena si tampoco cabe. Si el contador no se puede leer, se abre como siempre.
- **Reintentos:** audio y Wi-Fi, cada 5 s. Ethernet espera hasta 12 s y rechaza el adaptador, porque el USB de la
  consola está esperando respuesta; hay que volver a enchufarlo.
- El Wi-Fi AIC8800 no frena el Bluetooth del mismo adaptador.
- **Cámara:** AnyLink no abre ninguna cámara. Lo que el código llama cámara es la puntería con ratón, 16 KB una vez.

## Reservas con el juego en marcha

Se piden una vez y se conservan: captura de sonido, recepción Bluetooth, mapeos, perfiles, tablas de teclado, puntería, registro,
puente de red y Wi-Fi AIC8800. Las que pueden ocurrir en plena partida:

| Reserva | Cuándo | Por qué se queda |
|---|---|---|
| `config.ini`, 2 × 16 KB | al guardar un ajuste | Se devuelven al momento. Tenerlas fijas gastaría 32 KB siempre; las cubre el margen |
| `dongle.ini`, `wifi.ini`, `compat` | al recargar | Pequeñas y se devuelven en la misma función |
| Teclado de un perfil | al cambiar de juego | Solo con sección `[kbm]`; sin memoria, el teclado general |
| Audio USB, informe | la primera vez que se usan | Después no vuelven a pedir nada |
| Wi-Fi rtw88 y mt76 | al conectar el adaptador | Firmware y búferes; se devuelven al cerrar. El freno mira antes |
| Ethernet | al conectar el adaptador | Unos 2,2 MB, imposible tenerlos fijos. El freno mira antes |
| Cargador AIC8800 | al conectar el adaptador | 7,5 KB durante la carga |
| AmpJack (`platform_360.c`) y NetUsb360 | al conectar | Código de terceros; sin cambios |

## Pilas

Con `diag_verbose=1`, cada minuto: `[DIAG-MEM] pilas maximo/total en bytes: principal=…/… …`. Cada hilo rellena con un patrón la
parte libre de **su** pila y mira hasta dónde se ha gastado. Cuenta desde que empieza a medir; un hilo que no sale en la
línea no se ha medido. **No se ha reducido ninguna pila**: hace falta esa medida de una partida larga.

## Lo que se queda en la imagen

| Dato | Bytes | Por qué |
|---|---|---|
| `g_drv` (Bluetooth) | 49.280 | Lo leen el aviso de conexión, los ganchos y la IPC antes de iniciar; no demostrado |
| `g_slots` (`usb_hid`) | 31.232 | Bloques de transferencia y cierres en cuarentena |
| `g_slots` (`bt_hid`) | 24.096 | El mando virtual y la IPC lo leen desde otros hilos |
| `g_isoDma`, `g_micDma` | 12.288 y 8.192 | Transferencias USB, con alineación |
| `g_mecFrame` | 8.192 | Aviso de audio del sistema |
| `g_UsbEnet` | 7.880 | La red de la consola guarda punteros a él |
| `g_btUsbdRequests`, `g_btWorkerEvent` | 6.960 y 5.312 | Cola del DPC de USB |
| `g_dma` (informe) | sin cambios | Transferencia USB |

La fase X8A pasó a `/O1` `lang`, `title_gate` y `usb_filter` (636 bytes, ninguno trabaja por paquete ni por muestra). Medido en todos los módulos ahorra 25.896 bytes, pero casi todo está en red, Bluetooth y mandos.

## Margen de la imagen

Desde el 02/01/2027 (v6.2): 0x1F3000 en las tres variantes, quedan 53.248 bytes. Con las seis solicitudes incorporadas llegó a 0x201000
(`IMAGE_FAIL`). Lo que lo bajó:

- `mousehook_directaim.cpp` lee su archivo con `fopen`/`fgetc`. Usar `<fstream>` enlazaba la biblioteca de C++: no volver a incluirla en el plugin.
- `usb_bt_driver`, `mousehook_directaim`, `nic_arbiter`, `bt_hfp` y `usb_enet_hooks` pasan a `/O1`. Red, cifrado, audio, `bt_stack` y
  `xinput_virtual` siguen en `/O2`.
- `kPadPids`, `kPadGroups` y `kPluginRows` son `selectany`: una sola copia aunque las incluyan varios archivos.
- Los textos de los 9 idiomas van comprimidos (17 KB menos).

`scripts/check_image_size.ps1` se ejecuta en cada compilación: escribe el margen, falla con 0x200000 o más (`IMAGE_FAIL`) y avisa si
quedan menos de 32 KB (`IMAGE_LOW`).

## Pruebas

- `test_mem_cycles`: el módulo de audio real con un USB simulado. 20.000 conexiones, desconexión y fallo en cada petición, fallo de cada
  reserva, freno y cierre con sonido en marcha. Lo devuelto queda sin acceso: usarlo detiene la prueba (comprobado
  quitando a propósito la retirada del puntero).
- `test_mem_tables`: `OnceBuffer`, freno, pilas, informe (2.000 vueltas) y cargador AIC (6.000).
- `test_lang_texts`: los 117 textos idénticos en los 9 idiomas, comprimido roto, UTF-8 roto y sin memoria.
- `test_image_size`, `test_boot_undo`, `test_dpc_paths`, `test_sys_mem`.
- Sin prueba larga propia: los drivers Wi-Fi y Ethernet completos. De ellos se prueba la decisión del freno, no la conexión.
