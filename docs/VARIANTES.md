# Variantes de AnyLink 360 y cómo funciona cada hack

Para quien toque el plugin. Cada afirmación lleva su fuente entre corchetes; lo que no la tiene se
marca **no confirmado**. Nada de esto se ha probado en consola en la fase X12c.

Fuentes:

- [XU] `Byrom90/XeUnshackle`: README y `FreebootPatches.cpp`.
- [PP] `grimdoomer/Xbox360PeerPressure`: README y wiki (Softmod-Features). El hack es de código cerrado.
- [PL] `proferabg/pploader` 3568d92 (v1.2): `Main.cpp`, README y `patches/17559-retail`.
- [US] `InvoxiPlayGames/UsbdSecPatch`: `UsbdSecPatchPlugin.cpp`.
- [XC] `dispew/XInputCapsPatch`.
- [AB] `shutterbug2000/ABadAvatar`: README.
- [F1] free60.org/Hacks/Reset_Glitch_Hack · [F2] free60.org/Hacks/SMC_Hack.
- [PT] swarm.ptsecurity.com, "the long way to RGH3".
- [CM] consolemods.org, páginas RGH y DashLaunch. Solo por los extractos del buscador: la web
  responde 403 a la lectura automática y no se insistió.
- [B3] `sebastian09781/Blue360`: `docs/PRUEBAS.md`.
- [AL] código de AnyLink (archivo citado).

## 1. Resumen

| | RGH 1.2 / 2 / 3 | JTAG | ABadAvatar + XeUnshackle | Peer Pressure |
|---|---|---|---|---|
| .xex de AnyLink | RGH | RGH (el mismo) | XeUnshackle | PeerPressure |
| Persiste al apagar | sí | sí | **no** [XU][AB] | sí [PP] |
| Kernel | el de la imagen que se grabó; lo normal hoy es 17559 | igual | 17559 [XU] | 17559-retail es el que parchea pploader [PL] |
| Quién carga el plugin | DashLaunch, `launch.ini` | igual | DashLaunch cargado desde la app, `launch.ini` [XU] | pploader, `pploader.ini` [PL] |
| Trae UsbdSecPatch | no confirmado; depende de la imagen | igual | **sí**, 0x800D8748 [XU] | no confirmado; su lista de parches no lo nombra [PP] |
| AnyLink escribe UsbdSecPatch | sí, si no está | igual | **no**; si falta, avisa | sí, si no está |

## 2. RGH 1.2, 2 y 3

- **Arranque.** Un pulso de reset muy corto, con la CPU ralentizada, hace que la comparación del hash
  del siguiente cargador salga bien aunque no lo esté. En Fat se ataca CB y en Slim CB_A [F1].
  RGH 1.2 es RGH 2 con CPU_PLL_BYPASS después del POST 0xD8 [PT]. RGH 3 lo hace la propia SMC, sin
  chip aparte [PT].
- **Falla y reintenta.** El glitch acierta alrededor de una de cada cuatro veces y la SMC modificada
  reinicia hasta conseguirlo [F1]. Por eso un arranque lento o varios reinicios **antes** de la
  animación no tienen que ver con ningún plugin: todavía no hay kernel.
- **Parches.** Los del conjunto xeBuild/freeBOOT, en hipervisor y kernel. XeUnshackle dice aplicar esos
  mismos [XU].
- **Plugins.** DashLaunch lee `launch.ini` y carga `plugin1` a `plugin5`. La versión 3.21 es la última
  para 17559 [CM]. Usa el primer `launch.ini` que encuentra: USB 0, 1 y 2, disco duro, memoria interna,
  MMC y unidades de memoria (leído en el `launch.xex` que carga XeUnshackle). Las notas de la 2.x ponen
  la flash al final; en la 3.x, y el momento exacto de carga: **no confirmado**. pploader 1.2 mira
  `Usb:\pploader.ini` y luego `Hdd:\pploader.ini` (su código fuente).
- **Desactivar plugins.** Manager > Configuración > Plugins de la consola (`manager\plugin_slots.h`): la línea
  pasa a `;AnyLink-off pluginN = ...` y el slot queda vacío. Copia del ini en `<ini>.anylink.bak`. No escribe
  en la flash. Probado en una consola (29/12/2026); las demás variantes, sin verificar.
- **Memoria e hilos.** El plugin va a su base fija; AnyLink pide 0x91D00000 y su imagen no puede pasar
  de 0x200000 [AL, `xex.xml` y `.bat`]. Cuánta memoria de sistema queda libre: **no confirmado**.
- **Qué lo rompe.** Escribir en la NAND, dos plugins que se cargan en la misma base (GodStixTools usa
  también 0x91D00000, leído de su cabecera XEX) y dos plugins que enganchan la misma función.
- **RGH 1.2/2 frente a RGH 3.** La diferencia está en cómo se consigue el glitch, antes del kernel.
  No se encontró fuente de ninguna diferencia visible para un plugin, así que **no hay código aparte**.
  Lo que ya existía por RGH 3 (`HasForeignHookAt`, ganchos sin rama de 4 bytes ajena) no se ha tocado.

## 3. JTAG

- **Arranque.** Usa el fallo del gestor de llamadas del hipervisor del kernel 4532: el JTAG de la GPU
  pone la dirección y la SMC lanza la lectura DMA de la NAND. Solo en consolas sin la actualización del
  verano de 2009 [F2].
- Después arranca una imagen freeBOOT, con los mismos cargador de plugins y tipo de parches que RGH.
  Que el kernel que ve el plugin sea indistinguible del de RGH: **no confirmado**, aunque ninguna fuente
  dice lo contrario. Mismo binario que RGH, sin diferencias.

## 4. ABadAvatar + XeUnshackle

- **Arranque.** Un exploit de software (`BadUpdatePayload\default.xex`) que hay que repetir en cada
  encendido. Requiere 17559 y conviene desconectar la red [AB]. XeUnshackle parchea hipervisor y kernel
  en memoria y carga desde su propia memoria un `launch.xex` (DashLaunch) algo modificado; copia
  `lhelper.xex` al disco o al USB [XU].
- **Cuándo carga plugins.** Al salir de la app y volver al panel [XU]. Es decir, con la consola ya
  en marcha: el USB y la red ya están iniciados.
- **Parches que trae.** 0x800D8748 = `38600001 4E800020` (UsbdIsDeviceAuthenticated devuelve 1) y
  0x800F98E0 = `48000010` (WgcAddDevice salta una comprobación) [XU, US]. Los dos son para mandos
  XInput de terceros.
- **Qué lo rompe.** Actualizar o escribir la NAND: XeUnshackle pide no tocar FLASH [XU]. Enganchar
  funciones de XAM nada más arrancar dio pantalla negra al autor de Input Bridge (Omni360), que ahora
  espera 15 s.
- **Qué hace AnyLink** [AL, `xbox_hooks.cpp`]:
  - Lee el código de UsbdIsDeviceAuthenticated (ordinal 745). Si ya está el parche lo aprovecha y no
    escribe nada.
  - Si no está, **tampoco lo escribe**: avisa en pantalla, en el log y en el Manager. Un mando XInput
    sin licencia puede no responder; los mandos HID y Bluetooth no dependen de él. Se decidió así
    porque en este hack que falte significa que algo no salió como se esperaba, y volver a lanzar
    XeUnshackle es la solución limpia.
  - 0x800F98E0 solo se documenta. AnyLink lo escribió en su día en una dirección fija y daba E71 en
    kernels distintos; no vuelve a RGH.

## 5. Peer Pressure

- **Arranque.** Persistente: modifica la NAND y los sectores de seguridad de un disco mecánico. No vale
  para Corona ni Winchester. Añade unos 5 s y la SMC reintenta si falla [PP].
- **Parches.** Quita la protección de páginas (los XEX quedan en memoria de lectura, escritura y
  ejecución), las comprobaciones de firma, hash, versión, importaciones, región y revocación, y protege
  la NAND contra escritura [PP].
- **DashLaunch no funciona aquí**, ni sus plugins hechos para él: usa direcciones fijas y sus ganchos
  chocan con los del hack [PP]. Peer Pressure **engancha también la Guía de Xbox** [PP], la misma que
  usa el panel de AnyLink. Qué función concreta engancha: **no confirmado** (código cerrado). AnyLink
  mira las instrucciones antes de enganchar y encadena o cede, y lo dice en el log.
- **pploader.** Se carga desde `Hdd:\PeerPressure\pploader.xex` por un salto en el kernel 17559 retail
  (0x80061414) [PL]. Según su código:
  1. Espera a que termine la enumeración USB y 1 s más. **La espera del USB no tiene límite.**
  2. Crea solo los alias `Hdd:`, `Usb:` y `Usb0:`. Una ruta con `Hdd1:` o `Usb1:` no existe para él.
  3. Busca `Usb:\pploader.ini` y, si no está, `Hdd:\pploader.ini`. **Un ini en el USB tapa el del
     disco.** No mira `Hdd:\PeerPressure\pploader.ini`.
  4. El archivo tiene un máximo de 16.384 bytes; si es mayor no carga ninguno.
  5. Solo lee la sección `[Plugins]`, claves `Plugin1` a `Plugin5`. Una línea sin `=` se ignora. Si una
     clave se repite gana la última. Una ruta de 260 caracteres o más se descarta.
  6. No salta la marca BOM: con BOM pegada a `[Plugins]` la sección no se reconoce y no carga nada.
  7. Por orden, si el archivo existe, `XexLoadImage(ruta, 8, 0, NULL)`. Si falla solo lo escribe por
     DbgPrint: **en la consola no se ve nada**.
  8. Se queda 30 s en memoria (base 0x91F00000) y se descarga.
- **Qué lo rompe.** Una actualización de Peer Pressure borra pploader y hay que reinstalarlo [PL].
  Para recuperar la consola: un `pploader.ini` limpio en un USB [PL], que gana al del disco.

### Issue #64: "en la ruta correcta y no carga"

Comparación de cabeceras XEX de la variante PeerPressure:

| | 5.2.0 | 5.3.0 | 6.0 |
|---|---|---|---|
| Base | 0x91D00000 | 0x91D00000 | 0x91D00000 |
| Tamaño de imagen | 0x178000 | 0x179000 | 0x1F0000 |
| Módulo | DLL, exporta | igual | igual |
| Importa | solo xboxkrnl 2.0.21256.0 (mín. 2.0.0.0) | igual | igual |
| Cifrado / compresión | no / no | igual | igual |

- No hay nada en la cabecera que explique por qué uno carga y otro no. La imagen termina en 0x91EF0000,
  así que no pisa a pploader ni a xbdm (0x91F00000).
- **Demostrado y corregido.** Antes de X12c: el instalador escribía en una ruta que pploader no mira y
  una línea sin `PluginN=`. En X12c: se quita la marca BOM, no se escribe un ini de más de 16.384 bytes,
  Reparar cambia `Hdd1:` por `Hdd:` en la entrada de AnyLink, y el Manager dice cuándo el ini del USB
  tapa al del disco.
- **Sin demostrar.** Quien abrió el issue tenía el ini bien y otro plugin sí cargaba. Hipótesis:

| Hipótesis | Prueba en consola |
|---|---|
| XexLoadImage falla por falta de memoria | Dejar AnyLink solo en `Plugin1`. Si así carga, es memoria o choque con otro |
| Carga y falla al iniciar | Buscar `AnyLink360_alive.txt` en la raíz del disco y `AnyLink360.log` en `Apps\AnyLink 360`. Si existen, **sí cargó**, y la última línea dice dónde se paró |
| Hay un `pploader.ini` en un USB | Arrancar sin USB |
| Es cosa de la 5.3.0 | Con el mismo ini, probar 5.2.0 y 6.0 |
| Otro módulo ocupa 0x91D00000 | Quitar los demás plugins; GodStixTools usa esa misma base |

## 6. Qué decide AnyLink en ejecución

| Qué mira | Qué hace |
|---|---|
| Versión del kernel | UsbdSecPatch solo desde 13604: el ordinal 745 no existe como tal en los anteriores [US]. XInputCapsPatch solo en 17559 [XC] |
| Bytes de UsbdIsDeviceAuthenticated | Ya parcheado: lo usa. Salto de otro plugin, ceros o unos: no escribe. Resto: escribe (menos en XeUnshackle) y anota los bytes originales. **No se conocen los bytes originales de cada kernel**: no hay volcado del que citarlos, así que se registran en vez de exigirlos. En 17559 se compara además la dirección con 0x800D8748 |
| Bytes de 0x800F9F98 y 0x800F9FC8 | Tienen que ser los originales exactos; si no, no escribe [XC] |
| Al retirar un parche o gancho | Solo restaura si lo que hay sigue siendo lo suyo. Si otro plugin escribió encima, lo deja y lo dice en el log |
| Plugins de `launch.ini` / `pploader.ini` y módulos cargados | Tabla única `src\plugin_table.h`: quitar (con permiso), avisar, ceder o convivir |
| Arranques sin terminar | Tras 2 seguidos, el siguiente es mínimo. Ver el apartado 8 |

Diferencias entre variantes que **no se han hecho** por falta de fuente: tiempos de espera distintos,
menos memoria o menos hilos por variante, y ganchos distintos en RGH 3.

## 7. Los tres fallos de BT360, y qué pasa en AnyLink

Revisado leyendo el código, no en consola.

| Fallo | Qué lo evita en AnyLink | Qué queda |
|---|---|---|
| La red Wi-Fi de la consola deja de funcionar | Los ganchos de red solo se instalan con USB Ethernet o Wi-Fi por USB activados; los dos vienen apagados. Instalados, dejan pasar todo a la red original hasta que hay un adaptador USB listo. `NicArbiter_Shutdown` no los quita si un dueño no pudo cerrar, para no dejar un puntero a memoria borrada | Con USB Ethernet o Wi-Fi activados no está probado |
| Luz roja o cuelgue al arrancar | Kernel desconocido: no se registra el driver USB ni se escribe ningún parche. Los parches comparan kernel y bytes. El Bluetooth espera 20 s (ajustable de 8 a 60) antes de tocar el adaptador si la consola acaba de encenderse. Dos arranques sin terminar llevan al mínimo, que no engancha nada | Un cuelgue muy al principio, antes de que el disco esté listo, no se puede contar |
| Los puertos USB dejan de responder | El driver solo reclama las interfaces que conoce. Un `Initialize` que falla deja el módulo marcado como iniciado para que `Shutdown` lo limpie y retire el registro en USBD. Todas las esperas de cierre tienen límite (de 0,5 a 8 s) | Un adaptador que se cuelga por dentro sigue necesitando desenchufarse |

**Deshacer.** Los tres caminos de salida (excepción, cierre durante el arranque y cierre normal) pasan
por `StopAll()` en `main.cpp`, que recorre las fases en orden contrario. Antes eran tres copias, y dos
no quitaban el aviso de salida de juego (`CloudExitFix_Unregister`): si el plugin se descargaba, el
sistema podía llamar a memoria que ya no existía. `DLL_PROCESS_DETACH` espera ahora hasta 5 s a que
termine ese cierre; si el Wi-Fi por USB tarda sus 8 s máximos, no llega. `test_boot_undo` falla si algo
que se inicia no tiene su cierre.

Una fase que falla **sin** excepción (por ejemplo, el USB Bluetooth) no cierra las demás: se registra y
el resto sigue funcionando, como en la 5.3.

## 8. Arranque seguro

- **Qué cuenta.** Cada arranque se anota antes de leer ajustes y se borra 35 s después de haberlo
  iniciado todo: 15 s de margen más los 20 s (`bt_boot_guard_sec`) que el Bluetooth espera antes de
  tocar el adaptador, para que un fallo ahí también cuente. Sin esa espera son 15 s. Si se corta antes, cuenta como incompleto. Tras **2 seguidos**, el siguiente es **mínimo**:
  registro, comunicación con el Manager y aviso en pantalla. Sin ganchos, drivers ni parches.
- **Salir.** Si el mínimo aguanta 15 s, el siguiente arranque prueba otra vez el normal; si falla,
  vuelve al mínimo. En el Manager, AJUSTES TÉCNICOS tiene "Hacer normal el próximo arranque".
- **No cuentan** el apagado que la consola avisa, el cierre pedido, LB + RB ni un `boot.lock` puesto a
  mano. Quitar la corriente antes de ese margen sí cuenta; para eso el límite es 2 y no 1.
- **`safe_boot` en config.ini:** `1` automático (por defecto), `0` apagado, `2` siempre mínimo. Otro
  valor es `1`.
- **Archivo.** `AnyLink360.arranque`, 36 bytes, junto a `config.ini`, en el disco o USB del plugin.
  Nunca en la memoria interna. Dañado, ausente, de otra versión o sin sitio para escribirlo: arranque
  normal. Un arranque bueno lo escribe dos veces. La fase solo se guarda cuando el arranque anterior
  falló, así que el **primer** corte no dice la fase y el segundo sí.
- **Cambio frente a la 5.3.** Con `boot.lock` un solo corte ya daba modo seguro en el arranque
  siguiente. Ahora hacen falta dos. LB + RB sigue igual.

| Nº | Fase | Qué incluye |
|---|---|---|
| 1 | ajustes | config.ini ya leído; teclado, mandos, títulos y `launch.ini` |
| 2 | parches de kernel | UsbdSecPatch, XInputCapsPatch |
| 3 | red | Wi-Fi y Ethernet por USB |
| 4 | AmpJack | adaptador inalámbrico de Xbox y sus dispositivos |
| 5 | USB y Bluetooth | registro en USBD, audio USB |
| 6 | mando virtual | ganchos de XInput |
| 7 | panel de la Guía | ganchos de la Guía |
| 8 | captura de audio | |
| 9 | voz | ganchos de voz de AmpJack |
| 10 | primeros segundos | todo iniciado, sin llegar al margen; aquí empieza el adaptador Bluetooth |

Si la que falló es la 1, el mínimo no lee esos archivos.

## 9. Tabla de plugins

`src\plugin_table.h` la usan el plugin y el Manager. El instalador de PC y su script llevan copias entre
marcas `PLUGIN_TABLE`; `test_plugin_table` falla si difieren. Se mira el nombre de archivo; si no se
conoce, el nombre interno del XEX, y con el arranque ya estable los módulos cargados. **Nada se quita sin que el usuario
lo marque**; antes de escribir se guarda `.bak`. Tiendas, paneles y guías no se pueden quitar desde aquí.

| Plugin | Acción | Por qué y de dónde sale |
|---|---|---|
| blue360, bt360, bt_plugin, xbox360bt | quitar | Driver Bluetooth completo: el mismo adaptador, mando y audio que AnyLink. Listas de la 5.3 y [B3] |
| usbdsecpatch, xinputcapspatch | quitar | AnyLink ya lleva los dos parches [US, XC]. No es un choque: solo sobra. El plugin no avisa en pantalla |
| hiddriver, hid_filter, hidfilter, usbhid, xboxhid | quitar | Reclaman los mismos mandos USB. Listas de la 5.3 |
| x360remap | quitar | Cambia la entrada y parchea el kernel; nuevo en X12c |
| netusb360, usbnet360, cusbenet, usbenet | quitar | La misma Ethernet por USB. Listas de la 5.3 |
| ampjack, xw.xex, xw1.xex, xa.xex | quitar | AmpJack ya va dentro. Listas de la 5.3 |
| usb_audio, usbaudio, xbaudio | quitar | Audio USB. Listas de la 5.3 |
| wirelessinput360, inputbridge | avisar | Meten mandos virtuales; con los de AnyLink puede haber dobles |
| godstixtools | avisar | Misma base 0x91D00000, leída de su cabecera XEX. Que no puedan cargar juntos: **no confirmado** |
| omni360guide, guia360, nexusplugin | ceder | Enganchan la Guía. AnyLink encadena si el gancho es seguro y si no lo deja |
| hidmouse | ceder | Ratón propio para 240p Dream; AnyLink le deja el ratón y el teclado |
| nexuslink, gsnetiso | convivir | Solo red |

`bt360.xex` fue también el nombre de AnyLink. El plugin no se confunde consigo mismo aunque lo carguen
con ese nombre. El instalador ya no da por suya cualquier entrada `bt360`: la enseña y se elige.

Desde X9A, con el arranque estable sale una línea `[DASH]`: dashboard de `launch.ini` y si la Guía y los mandos
son solo de AnyLink, compartidos, cedidos o enganchados encima, y por qué módulo. Ver `docs/extra/NUBE.md`.

**Límite:** un plugin desconocido con nombre desconocido no se detecta. Tampoco se lee el nombre interno
al instalar por FTP, porque habría que descargar el archivo entero.

## 10. Contexto de los mandos virtuales (0x10000005)

**No se ha cambiado.** `kCtxBase` sigue en 0x10000005 y no hay opción para probar otra clase.

- XInputd lee el contexto como `(clase << 28) | índice`. Con la clase 6, sacar un USB con un mando virtual
  aparcado ya no cuelga la consola, pero con un mando **activo** se sigue congelando, incluso sin
  contexto virtual [B3]. No es la causa única.
- El emulador de Xbox clásica reconoce 0x10000005 a 0x10000008 [AL, `docs\FIX_OG_XBOX_2026-12-16.md`].
  Con otra clase habría que volver a ligar los mandos al entrar y salir de él, y eso no se puede
  comprobar sin consola. El riesgo es dejar sin mando los juegos clásicos, que hoy funcionan.
- Para probarlo haría falta una compilación aparte: clase 6, un mando Bluetooth activo, sacar un USB, y
  luego abrir y cerrar un juego de Xbox clásica.

## 11. Detección de la variante, actualizador y vuelta atrás

Sin probar en consola. El código compartido está en `src\common\`; el instalador de PC sigue las mismas
reglas en `installer\src\SetInstaller.cs`.

- **Variante** (`hack_detect.h`). Manda lo que está en marcha (plugin y cargador en memoria); si no hay
  nada, los archivos: `pploader`, XeUnshackle/BadUpdate y el AnyLink ya instalado. Con un `launch.ini`
  solo, o con señales que se contradicen, **pregunta**. `hack_type` en `config.ini` (`auto`, `rgh`, `xe`,
  `pp`) o el ajuste del instalador en la PC ganan hasta volver a Automático; si no coincide con lo
  detectado, avisa y pide una segunda confirmación. Una señal fiable de RGH o JTAG en el kernel: **no
  confirmada**, no se usa.
- **Se cambia el conjunto entero.** `update_manifest.json` dice versión, compilación, y tamaño y SHA-256
  de cada archivo; tiene que coincidir con `SHA256SUMS.txt`. Una release sin manifiesto (la 5.3.0) no se
  instala nunca desde la 6.0. `update.txt` y `firmware.txt` siguen saliendo igual para el Manager de la 5.3.
- **Orden.** Copia en `\AnyLink\backup\<versión>` (se guardan dos), archivos nuevos como `.new`,
  comprobación, diario en `\AnyLink\update\journal.txt`, cambio de nombres (datos, Manager, plugin y, el
  último, el ini que lo carga), relectura de todo y solo entonces borrado de lo que sobra.
- **Vuelta atrás sola.** Una instalación cortada la deshace el plugin al arrancar, el Manager al abrirse o
  el instalador al conectar. Una versión recién puesta que falla dos arranques seguidos sin haber
  completado ninguno, también (`pending.txt`). Después del primer arranque bueno ya no: un fallo
  posterior no es de la actualización. Con `safe_boot=0` no se cuentan arranques y esto último no funciona.
- **Si cambiaste `launch.ini` o `pploader.ini` después de actualizar**, volver atrás no los restaura ni los
  borra. La copia anota cómo dejó la instalación cada ini (`put=`); si el actual es otro, se conserva. Si no
  cargaría el plugin que vuelve, cambia solo la línea de AnyLink (o usa un hueco). Si no se puede (cinco
  plugins ajenos, UTF-16, más de 16 KB), el tuyo queda al lado como `.bak`, vuelve el de antes y se avisa.
  La decisión va en el diario (`own=`) antes de tocar nada, así que un corte la respeta. Lo mismo vale para
  la vuelta sola tras dos arranques fallidos. Una instalación cortada a medias sí restaura el ini tal cual.
- **Otra unidad.** Si la copia nombra un USB que no está, volver atrás no toca nada y pide conectarlo. Al
  arrancar, el plugin da letra a esa unidad y la espera 8 s; si no aparece, lo termina en otro arranque.
- **Borrado.** Solo lo que un registro anterior o la lista `legacy_files.h` dicen que es de AnyLink y el
  usuario no ha cambiado. Lo desconocido se queda y se anota en el log.
- **Firma.** `SHA256SUMS.sig`, hecha con `tools\sign_release.ps1 -Dist`. Si está y no vale, no se instala
  nada. Una release sin firma se sigue aceptando. La clave privada la guarda el autor fuera del repositorio.
- **Dashboards** (`dash_detect.h`). Las imágenes solo se copian en la carpeta `FFFF3601_...` que Aurora
  crea cuando añade el Manager a su lista. Omni 360, Series 360 y otros se detectan, pero no hay una
  carpeta de imágenes documentada y no se escribe en ellos.
- **Pruebas:** `test_hack_detect`, `test_variant_select`, `test_manager_semver`,
  `test_manager_update_verify`, `test_manager_rollback`, `test_set_release` y `tests\installer\run.cmd`.
