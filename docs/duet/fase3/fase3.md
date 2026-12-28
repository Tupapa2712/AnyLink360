# Fase 3, paso 1: análisis de logs de usuarios (#55, #61, #64, #68)

Logs en `docs\duet\fase3\logs\` (ignorados por git). `L` = línea del log; `t` = ms del log. HECHO = se ve en el log o en el código; HIPÓTESIS = sin comprobar.
Los 4 usuarios usan builds 5.3.0 (`20261223-0214+4e162d63`). Nada de esto está verificado en consola.

## #55 NexiGo NS32 (057E:2009, cable)
Build RGH 5.3.0, kernel 17559 (L112-143), instalado en Hdd1, sin dongle BT. El log trae antes un arranque de 5.0.0 (L2-108) sin el mando conectado.

HECHOS
- 261 ciclos entre L200 (t=74784) y L1323 (t=175504), con periodo casi siempre de 383-400 ms. Siempre 057E:2009; nunca aparece otro VID:PID.
- `reports=0 armed=0 inFlight=0` en toda la telemetría (L373, L549, L719, L882). Nunca se llega a recibir un reporte.
- El RemoveDevice llega DENTRO de `RunInitSequence`: `SubmitInterruptIn` sale sin armar porque `removing` ya es 1. "conectado" y "desconectado" salen juntos porque ambos avisos se imprimen en la vuelta siguiente del hilo. El handshake 80 02 / 80 04 no llega a enviarse, así que no es la causa.
- El corte no cae siempre tras la misma petición EP0:
  - 184 ciclos (70 %): el GET Report descriptor terminó bien (`campos=23`, p. ej. L201); el corte cae después, al abrir los endpoints.
  - 58 (22 %): falla antes o durante el GET Report descriptor ("perfil fijo ... sin descriptor", `campos=0`, a 116-150 ms del match; p. ej. L205). SET_IDLE va justo antes y no deja log: no se distingue cuál de los dos.
  - 6: "GET config header fallo" a 17-34 ms (L255, L387). 1: "GET config full fallo" a 83 ms (L319). 12: corte sin ningún mensaje (L512, L515).
- Los cortes tempranos se repiten cada ~5,4 s (t=90772, 96196, 101603, 107043, 112434...).
- La init es lenta: 150-185 ms de "match" a "conectado". Cada paso espera con `Sleep(5)` (`CtrlTransfer`, `UsbdDpc_Open*`) y cada línea de log abre y cierra el archivo (unos 16 ms), empezando por la de "match aceptado", que se escribe antes de la init.
- hiddriver360 (GPL-3; solo leído, no copiar) abre EP0 en el propio AddDevice y encadena por callbacks SET_CONFIGURATION(1) -> GET Report descriptor -> abrir IN -> armar IN. No relee config, no manda GET_CONFIGURATION ni SET_IDLE. Envía 80 02 solo tras el primer reporte IN y 80 04 tras el segundo.
- En 5.3.0 ya no se abren slots extra ni slots `[XV]` (0 líneas), pero durante el bucle no sale ningún `[BT-COLD] Intento`: cada AddDevice llama a `ColdState_ResetOnHotplug` y aplaza la búsqueda del dongle BT.

HIPÓTESIS
- Causa más probable (confianza media): el chip abandona a los ~100-170 ms si nadie sondea su Interrupt IN; nuestra init tarda más. A favor: el corte depende del tiempo y no de una petición, y hiddriver360 arma IN en mucho menos.
- Alternativa (baja-media): SET_IDLE(0) o la relectura de config lo provocan con retardo. El log no permite separarlas; la init mínima cubre las dos.
- Si dejamos de reclamarlo, el chip puede pasar solo a 0079:181C (visto en Linux) y ese ID ya lo acepta `UsbFilter_IsKnownGamepadVid`.

QUÉ HACER: el log no basta para cambiar la secuencia por defecto (el Pro real tiene el mismo VID:PID).
1. `hid_switch_minimal_init` en `config_store.*` (0 por defecto, copiar el patrón de `bt_worker_event`, líneas 144, 740, 979, 1052, 1225). Con 0, comportamiento idéntico.
2. Con 1 y solo 057E:2009, en `src\usb_hid.cpp`:
   - `ServiceSlot`: ejecutar la init pendiente ANTES de `ServiceSlotNotifications` (ahorra la línea de log).
   - Rama propia al inicio de `RunInitSequence`: abrir EP0; SET_CONFIGURATION(1); GET Report descriptor (0x81/0x06/0x2200, límite 100 ms, resultado ignorado); abrir IN 0x81 y armarlo; abrir OUT 0x01. Sin GET config, GET_CONFIGURATION ni SET_IDLE.
   - Endpoints fijos según L201: IN 0x81, OUT 0x01, 64 bytes, intervalo 8. Familia y perfil fijos de `Hid_LookupProfile`, como la ruta "perfil fijo" actual.
   - Antes de armar IN: poner a cero ring y contadores y `ready=1` (el callback solo rearma con `ready`). `pad.valid=0` y `switchHsState=SW_HS_WAIT_INIT`, como hoy.
   - Sondeo de 1 ms en vez de 5 solo en esta rama (parámetro con valor por defecto 5 en `CtrlTransfer` y en las dos `UsbdDpc_Open*`).
   - Al terminar o cortarse, UNA línea con el último paso completado y los ms desde AddDevice: es el dato que hoy falta.
3. Freno de bucle, activo siempre: `HidReconnectLoopPolicy` pura en `src\hid_stability_policy.h`.
   - Cuenta en `HidUsb_RemoveDevice` solo ciclos con `reports==0`. 5 en 10 s -> bloqueo de 30 s. Un reporte real pone el contador a cero. Solo átomos: ese callback corre en DISPATCH_LEVEL.
   - Límite real: `HidUsb_MatchInterface` no recibe ni puerto ni nodo. Clave VID:PID:interfaz en Match, más el puntero de nodo de AddDevice para no sumar ciclos de puertos distintos (en los logs cada puerto conserva su puntero). Durante el bloqueo, un segundo mando idéntico en otro puerto tampoco se reclama: anotarlo en HANDOFF.
   - Bloqueado: Match devuelve false antes de `ClaimMatch`. OJO: `usb_bt_driver.cpp` ~2802 marcaría entonces `[HID-OBS]` en cada ciclo; silenciarlo para ese VID:PID mientras dure el bloqueo. Una sola línea al bloquear, escrita desde el hilo, no desde el callback.
4. Pruebas en `test_switch_pro_timing.cpp`: 4 ciclos no bloquean; el 5.º en <10 s sí; 5 en >10 s no; ciclos con reportes no cuentan; se libera a los 30 s; nodo o VID:PID distinto no suma; paso por cero del reloj de 32 bits; orden de la init mínima (IN armado antes de 80 02) y que solo aplica a 057E:2009 con el ajuste en 1.

## #60 PowerA 20D6:576D (sin log; nota de código)
- `Hid_UsesPs3OutputProtocol` (`hid_parse.cpp:304`) lo mete en la ruta PS3. `test_v5_fixes.cpp:1321` afirma justo eso: hay que INVERTIR ese caso (mismo conteo, 308) y conservar el del DS3 (línea 1323).
- TRAMPA (HECHO, código): no basta con sacarlo de esa ruta. Si el dongle tiene endpoint OUT, `ServiceSlotRumble` cae en la rama genérica (`usb_hid.cpp:1861`) y le envía 8 bytes `00 08 00 L R...`. Hace falta un predicado propio (p. ej. `Hid_RumbleUnsupported(vid, pid)` en `hid_parse`) con salida al principio de `ServiceSlotRumble`; probarlo en host con 576D sí, DS3 y 20D6:576E no.

## #61 Orbita OT-PCG19 (20BC:5500)
RGH2 Falcon (según el usuario). 15 arranques: 9 en kernel 16747 (5.1.0/5.2.0) y 6 en 17559 (4 de 5.2.0, 2 de 5.3.0: L1946 y L2066). authPatch=1, driver USBD el primero de la lista (L1977).

HECHOS
- 20BC:5500 no aparece NI UNA VEZ en este log, tampoco en 16747. Donde sí aparecía es en el log antiguo del issue (v4.1, 16747): `[BT-COLD] Nodo c=0 p=0 d=0: VID=0x20BC PID=0x5500 cls=0x00/00/00`, repetido durante minutos y sin reclamar.
- En los dos arranques de 5.3.0 no hay `match aceptado`, ni `[HID-OBS]`, ni `[HID-COLD]`. Una interfaz HID rechazada por el filtro dejaría `[HID-OBS]`: el receptor no llega a MatchDevice después de cargar el plugin (t≈9,5 s).
- El barrido de t≈32,4 s (L2030-2036, L2150-2156) no ve nada en c=0; solo c=1 p=2 (driver ajeno; en el log antiguo era 045E:02AD) y c=3 p=4 (045E:0291). Tabla UnrecognizedPort: 0 entradas (L2029, L2149).
- Solo un arranque de 17559 (5.2.0, L1813) tiene un nodo en c=0 p=0, "driver ajeno/gestionado". No salió `[HID-COLD]`, y 20BC:5500 está en su lista: casi seguro no era el receptor (en el log antiguo ese puerto también tuvo un 045E:028E).
- El filtro ya acepta 20BC:5500 en la interfaz 0 y en frío (`usb_filter.cpp:21` y `:47`).

HIPÓTESIS
- El receptor no enumera, se cae del bus al arrancar (cuadra con el parpadeo rojo) o no estaba conectado en esas pruebas. Con este log no se pueden separar (confianza alta en "no llega"; baja en el porqué).
- Problema latente: si el segundo mando va en la interfaz 1, `UsbFilter_ShouldClaim` lo descarta (`ifNumber != 0 && Is24GHzDongle`). Sin descriptores no se sabe si usa dos interfaces o dos Report ID.

QUÉ HACER: ningún cambio de filtro ni de reset. En el informe del paso 7 incluir siempre la lista de puertos raíz (c/p/d, VID:PID o "vacío", quién lo gestiona) aunque el receptor no aparezca, y los descriptores de TODAS sus interfaces. En PRUEBAS_Y_LOGS: conectar el receptor con la consola ya en Aurora y, aparte, en otro puerto, y mandar log e informe. Prueba host: opcional, un caso en `test_v5_fixes` que fije 20BC:5500 if=0 HID reclamado (cambia el conteo: anotarlo).

## #64 Peer Pressure 1.1.568 + pploader 1.2 (manager.log)
Manager 5.3.0 en Hdd1. El log del Manager no guarda ni kernel ni variante del plugin. 7 sesiones (L1, L151, L202, L246, L435, L487, L746).

HECHOS
- `IPC attach+ready=0` en las 7 sesiones: el plugin nunca estuvo cargado.
- Las dos instalaciones (L63-64 y L480-481) bajan bien `AnyLink360_PeerPressure.xex` (sha256 OK) y escriben `Hdd1:\PeerPressure\pploader.ini` con `slot=0`: ruta que pploader no lee y sin `PluginN =`.
- pploader (código público) lee `Usb:\pploader.ini` y, si no existe, `Hdd:\pploader.ini`, sección [Plugins], Plugin1..5. "Archivo encontrado" solo miraba si el .xex existía en disco; "no cargado" es IPC=0. De ahí el mensaje.
- La fase 1 lo cubre: `PpLoaderIni_EffectivePath` / `PpLoaderIni_Edit`, limpieza del ini antiguo y `[PP] state=...` (`RefreshPeerPressureState`). El caso 1 de `test_pploader_ini` es el archivo roto del issue.
- No cubierto y menor: 688 de las 826 líneas son `[UPDATE] Ruta del Manager (LDR)`, una por segundo mientras no hay plugin. Sigue en 6.0 (`manager_update.cpp:577`, llamado desde `CheckPluginFileOnDisk`, `manager_app.cpp:1063`).

HIPÓTESIS: tras reinstalar pploader, su ini nuevo no tenía AnyLink (confianza alta). El usuario dice que antes lo puso a mano en la ruta correcta y tampoco cargó: no se descarta un fallo de carga del .xex en Peer Pressure, y el log no lo registra.

QUÉ HACER: no tocar el editor de ini. En `manager_update.cpp`, registrar la ruta (líneas 536, 541 y 577) solo la primera vez o cuando cambie. Un caso nuevo en `test_pploader_ini`: ini raíz recién creado con solo el plugin térmico + ini antiguo con la línea suelta -> AnyLink en el primer hueco, térmico intacto y antiguo limpio. En PRUEBAS_Y_LOGS: pedir la línea `[PP] state=`; si dice "listado y no cargado", es un problema de carga, no de ini.

## #68 DS4 + DS3 por cable
Build RGH 5.3.0 en Usb0, kernel 17150 (L9, L26, L49), no 17559. Primer arranque: crea config.ini (L4). Un solo arranque.

HECHOS
- El log termina a los 77 s (L111). NO contiene el juego, el reinicio, un cambio de título ni un juego de Xbox original. Tampoco hay ninguna línea de memoria. No sirve para saber la causa.
- DS3 (054C:0268): un corte al conectar (L41-42) y estable desde t=18410. DS4 (054C:09CC, if=3) estable desde t=50220. `errors=0`; `dropped` sube despacio (DS3 125 -> 183, DS4 4 -> 16).
- L28: sin firma de 17559, las llamadas USBD van en "modo directo": `PostBtUsbdCall` las ejecuta en el hilo que llama, sin serializar con el DPC de USBD. Afecta también a la vibración de cada mando.
- `ReadPadSnapshot` (`usb_hid.cpp:1383`, y su copia en `bt_hid.cpp:1127`) reintenta 4 veces sin espera; si coincide con una escritura devuelve ceros y `Hook_XInputdReadState` responde "no conectado". En modo Xbox clásico esa es la única ruta de lectura.

HIPÓTESIS
- Reinicio: carrera en USBD por el modo directo en 17150 (baja-media). Fuga de memoria u otra causa: sin datos.
- Avisos en juegos clásicos: lectura fallida de la instantánea (media-baja) o cortes USB reales (baja). Los contadores lo dirán.

QUÉ HACER: solo diagnóstico, no hay causa demostrada en el log.
1. `[DIAG-TITLE]` y `[DIAG-MEM]` según el paso 8, añadiendo kernel, `usbd=dpc|directo` y, por slot, reconexiones, `dropped`, `errors` y lecturas de instantánea fallidas. Ese contador es solo un `InterlockedIncrement`: nada de log dentro del hook, puede colgar XeFu.
2. Escribir las líneas desde el hilo principal (`main.cpp`, tras `Xv_OnTitleChanged`, ~556-597). `[DIAG-MEM]` solo con `diag_verbose=1`.
3. No serializar a ciegas en 17150 (faltan las direcciones) ni cambiar el lector ahora. Si el contador confirma fallos, el arreglo es devolver la última instantánea válida.
4. Formato e intervalo de 60 s como lógica pura con prueba host: una línea por cambio de título, ninguna `[DIAG-MEM]` con `diag_verbose=0`, sin repetición antes de 60 s.
5. En PRUEBAS_Y_LOGS: `diag_verbose=1`, jugar hasta el reinicio y mandar el log del arranque anterior; probar también sin vibración.

#67 no tiene log: solo recibe `[DIAG-TITLE]`.
