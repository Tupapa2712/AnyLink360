# Mapeo automático de mandos

**No se ha probado en una consola.**

## En qué orden se elige

Al conectar cualquier mando, se usa lo primero que exista:

1. Tu mapeo para ese mando en ese juego.
2. Tu mapeo para ese mando.
3. La lista de mandos conocidos (`pads.db`).
4. Lo que AnyLink ha hecho siempre.

Después se aplican, como siempre, los perfiles de periféricos y el remapeo de botones. **`remap.ini` y los perfiles guardados de la 5.3 y la 6.0 se leen igual y no se tocan.**

## Tu mapeo

Un archivo de texto por mando en `mappings\`, junto al plugin, en la unidad donde esté instalado. Vale para todos los transportes:

| Archivo | Vale para | Gana a |
|---|---|---|
| `VVVV_PPPP_usb_TTTT.cfg` | ese mando concreto | los dos de abajo |
| `VVVV_PPPP_usb.cfg` | ese modelo por ese transporte (`usb`, `bt` o `ble`) | el de abajo |
| `VVVV_PPPP.cfg` | ese modelo | — |

`VVVV` y `PPPP` son el VID y el PID. `TTTT` distingue dos mandos iguales: 4 cifras calculadas a partir de su dirección Bluetooth, de la que no se puede volver atrás, o el puerto del adaptador de GameCube. Por USB, dos mandos iguales no se distinguen. Para llevarte un mapeo a otra consola, copia el archivo.

```ini
# Vale en todos los juegos
[global]
a = button 0
b = button 1
# los dos a la vez = Guide
hotkey = button 0 + button 1
# cualquiera de los dos
up = hat 0 1, button 12
lefttrigger = axis 3 full
leftanalogup = axis 1 -1
leftanalogdown = axis 1 1
deadzone.left = 12
curve.right = 1

# Solo cambia esto en Halo 3; lo demás sale de [global]
[title:4D5307E6]
rightshoulder = button 5
```

Los comentarios van en su propia línea, con `#` o `;`, o detrás de una sección: `[global]  ; nota`.

| Entrada | Nombres (los de RetroBat) |
|---|---|
| Botones | `a` `b` `x` `y` `start` `select` `hotkey` (Guide) `leftshoulder` `rightshoulder` `leftthumb` `rightthumb` |
| Cruceta | `up` `down` `left` `right` |
| Gatillos | `lefttrigger` `righttrigger` |
| Sticks | `leftanalogup` `leftanalogdown` `leftanalogleft` `leftanalogright` y los mismos con `right` |

| Guitarra | `whammy`: palanca de trémolo, en reposo a cero |
| Batería | `drumred` `drumyellow` `drumblue` `drumgreen` y `cymbalyellow` `cymbalblue` `cymbalgreen` |

### Guitarra, batería y volante

Casi todo se dice con los nombres normales. Solo se añadieron los que no se podían expresar:

| Instrumento | Con los nombres normales |
|---|---|
| Guitarra | trastes verde `a`, rojo `b`, amarillo `y`, azul `x`, naranja `leftshoulder`; púa `up` y `down`; inclinación `rightanalogup` |
| Batería | pedal `leftshoulder` |
| Volante | giro `leftanalogleft` y `leftanalogright`; acelerador `righttrigger`; freno `lefttrigger`; embrague `rightanalogup` |

- `whammy` va de un extremo al otro del stick derecho. Con `rightanalogright` empezaría a la mitad.
- Los parches y platillos pulsan varios botones a la vez, como una batería de Xbox 360: el color más una marca (0x0080 parche, 0x0200 platillo), y los platillos amarillo y azul, además, arriba o abajo de la cruceta.
- Una versión anterior de AnyLink se salta estos nombres. El resto del archivo le vale.

| Origen | Significado |
|---|---|
| `button N` | botón N, desde 0 |
| `hat 0 D` | cruceta: 1 arriba, 2 derecha, 4 abajo, 8 izquierda |
| `axis N 1` o `axis N -1` | medio eje, positivo o negativo |
| `axis N full` o `axis N fullinv` | el eje entero, para gatillos |
| `origen + origen` | los dos a la vez |
| `origen, origen` | cualquiera |
| `none` | nada |

| Opción | Valores |
|---|---|
| `complete` | 1 = lo que no nombras no hace nada; 0 = sigue como estaba (de fábrica) |
| `deadzone.left`, `deadzone.right` | 0 a 90, en % |
| `curve.left`, `curve.right` | 0 lineal, 1 suave, 2 rápida |
| `invert.leftx`, `invert.lefty`, `invert.rightx`, `invert.righty` | 0 o 1 |

- **Ejes en mandos con descriptor HID:** 0 X, 1 Y, 2 Z, 3 Rx, 4 Ry, 5 Rz, 6 Slider.
- **Ejes en los demás y por BLE:** 0 y 1 stick izquierdo, 2 y 3 derecho, 4 LT, 5 RT. La Y crece hacia abajo.
- Una línea que no se entiende se salta y se anota en el log. Las claves desconocidas se ignoran: serán de una versión posterior.
- Tamaño máximo: 8 KB (4 KB si se escribe desde el Manager).
- Con el modo Emulador activo, en los mandos de Wii y GameCube solo cuenta la sección de ese juego.
- Un perfil por juego ([extra/PERFILES.md](extra/PERFILES.md)) se aplica después y manda sobre estos archivos.
- **Límite:** mientras pulsas una combinación, sus botones no salen por separado, pero el primero puede verse un instante antes de llegar el segundo.

## La lista de mandos conocidos

`pads.db` (25.752 bytes, 858 mandos) sale de SDL_GameControllerDB (licencia zlib), commit `3fcd764d7663159540146fc2840e044938581c1e`. Se instala junto al plugin y se lee del disco una vez por mando. No está dentro del plugin.

Para rehacerla: `python scripts\gen_pad_base.py gamecontrollerdb.txt pads.db`.

### Por qué solo las líneas de Windows

Un mapeo de SDL dice "botón 3" y "eje 2" según el orden en que cada sistema numera los controles. Ese orden solo coincide con el del descriptor HID en DirectInput:

- SDL (`SDL_dinputjoystick.c`, `EnumDevObjectsCallback` y `SortDevFunc`) ordena los objetos por su posición en `DIJOYSTATE2`: X, Y, Z, Rx, Ry, Rz, Slider.
- Los botones van por su número de uso HID: botón n de SDL = uso n + 1.
- Linux y macOS numeran de otra forma, así que sus líneas no se usan. Las de Windows con otro controlador (XInput, HIDAPI, RawInput) tampoco.

De 874 líneas de Windows quedan 858: 5 son de otro controlador y 11 no se pueden expresar aquí.

### A qué mandos se aplica

Solo a los que AnyLink no conocía y cuyo orden es seguro. Todo esto a la vez:

- mando genérico, con descriptor, y fuera de los perfiles de AnyLink, de la tabla de tipos de SDL y de los VID `0079` y `0810`, que tienen su propio orden;
- no es guitarra, batería ni volante;
- un solo identificador de informe, como mucho una cruceta, ejes sin repetir y botones seguidos desde el 1;
- el mapeo no nombra ningún botón, eje o cruceta que el mando no tenga;
- no has cambiado nada en el remapeo de botones ni has invertido A y B: si ya lo arreglaste, no se te descoloca.

381 de los 858 no los conocía AnyLink. **Esos pueden cambiar de botones respecto a la 6.0 anterior.** Se apaga en el Manager con USAR LA LISTA DE MANDOS CONOCIDOS, o con `known_base=0` en `pad_modes.ini`.

Si `pads.db` falta, está dañada o es de otra versión, todo queda como antes.

Formato: `APDB`, versión 1, tamaño de registro 30, cantidad (16 bits), CRC32; registros ordenados con VID, PID, un byte por cada una de las 25 entradas y uno de relleno. Todo en big-endian.

## Aviso de mando nuevo

La primera vez que un modelo recibe un mapeo de la lista, sale un aviso en tu idioma. No se repite: los modelos vistos quedan en `mappings\seen.txt`. Se apaga en el Manager.

## Para el asistente y el editor de perfiles (X2 y X4)

Ordinal 92, `AnyLink360_PadMap(op, arg, info)`, en `src\anylink_ipc.h`. En el Manager: `QueryPad` y `PadMapOp`. Antes de llamar: `magic` = `ANYLINK_PADMAP_REQUEST_MAGIC` y `structSize`. Devuelve 1 o 0.

| Operación | `arg` | Datos |
|---|---|---|
| `QUERY` | número de mando, desde 0 | entrada: `value` = Title ID para `titleMode`, 0 = el actual. Salida: todo lo demás; `count` son los mandos listos |
| `RESET` | número de mando | borra sus archivos |
| `READ` | número de mando | salida: `text`, `textLen`, `value` = alcance |
| `WRITE` | número de mando | entrada: `text`, `textLen`, `value` = alcance (1 modelo, 2 transporte, 3 este mando), `titleId` = sección de juego que se comprueba |
| `LIVE` | número de mando | salida: `text` empieza por `AnyLinkPadLive`: botones, cruceta y ejes crudos, y el resultado del mapeo. El plugin solo lo guarda mientras se pregunta (se para a los 2 s) |
| `SET_OPTION` | `PadOption` | `value` |
| `SET_TITLE_MODE` | Title ID | `value`: 0 sin ajuste propio, 1 Xbox, 2 Emulador |

- `source`: 0 AnyLink, 1 lista, 2 usuario, 3 usuario en este juego. `newPads` sube con cada mando nuevo con mapeo automático.
- `WRITE` no guarda si hay una línea mal. Solo comprueba `[global]` y la sección de `titleId`.
- `WRITE` con `textLen` 0 borra solo el archivo de ese alcance.
- `RESET` borra también los archivos que comparten otros mandos del mismo modelo.
- El guardado escribe un `.tmp`, deja el anterior en `.bak` y cambia los nombres. El cambio se aplica entre dos informes; los archivos se leen siempre fuera de los hilos de entrada.
- Leer y evaluar un mapeo no depende de la consola: `PadMap_Parse` y `PadMap_Eval` (`src\pad_map.h`).
- X4: `profiles\<TitleID>.ini` debe heredar de esto. El orden sería perfil del juego, sección `[title:]`, `[global]`, lista y AnyLink.
- Las entradas nuevas van al final de `PadTarget`, sin reordenar: el orden es el de `pads.db`, cuyos registros solo llevan las 25 primeras.

## Asistente de mapeo (Manager, Controles)

Pide las entradas una a una y las marca en el dibujo de tu mando. No escribe nada hasta el final.

| Con el mando que configuras | Qué hace |
|---|---|
| pulsar y soltar | asigna |
| mantener 1 s | salta el paso |
| mantener dos botones 1 s | vuelve al paso anterior |
| mantener dos botones 3 s | cancela |
| al final, mantener 1 s | A guarda, X vuelve, B cancela (con los botones recién asignados). Si saltaste A, cualquiera guarda |

Con otro mando: X salta, Y vuelve, B cancela y, al final, A guarda.

- **Reposo:** primero mira dónde descansa cada eje. Uno que descansa en un extremo es un gatillo y cuenta entero (`full` o `fullinv`); los demás, por medio eje con signo. Un botón que sigue pulsado tras 3 s se ignora.
- **Botón y eje a la vez:** en gatillos y sticks gana el eje; en el resto, el botón. La cruceta prefiere `hat`.
- **Sticks:** con un lado basta; el contrario es el otro medio eje. Si el stick descansa lejos del centro, añade la zona muerta que hace falta.
- Lo repetido se rechaza y dice quién lo usa. Guide y la batería admiten dos botones a la vez.
- Se cancela solo si el mando se desconecta o nadie toca nada en 2 minutos.
- **Guardar para:** el modelo, el modelo por esa conexión o solo ese mando. Si ya hay un archivo más concreto, los más generales no se ofrecen: quedarían tapados. Bórralo antes.
- **Por juego:** cambia solo la sección de ese juego. Lo que saltes queda como `none`, para no heredarlo.
- Al guardar se conservan los comentarios, las otras secciones, la zona muerta y las curvas. Las inversiones se quitan: el sentido ya queda aprendido.
- BORRAR ESTE MAPEO quita lo del juego elegido; si no queda nada, borra el archivo.

### Exportar a RetroBat

Escribe `Apps\AnyLink 360\export\VVVV_PPPP_es_input.cfg`. Copia el bloque `<inputConfig>` dentro del `es_input.cfg` de RetroBat (`emulationstation\.emulationstation`), antes de `</inputList>`.

- Solo para mandos genéricos: en los demás AnyLink numera botones y ejes a su manera, y RetroBat ya los trae.
- El GUID es el de DirectInput: `03000000`, VID y PID con los bytes al revés. RetroBat lo busca por GUID y nombre.
- `a` y `b`, y `x` e `y`, van cambiados: RetroBat los nombra por la posición de Nintendo.
- Las combinaciones no caben en ese formato y no se exportan.
- **Sin probar en un RetroBat de verdad.**

## Probador

Compara tres cosas a la vez: lo crudo (la misma numeración que los `.cfg`), el dibujo y lo que recibe el juego, con los nombres de RetroBat. La banda clara de cada eje es el mínimo y el máximo vistos; mantener Y los borra. El círculo amarillo es la zona muerta de tu mapeo: si no pones ninguna, queda solo el margen fijo del mando virtual, alrededor del 9 %, que se aplica siempre.

Los mandos que ya llegan en formato Xbox (los de 360 y los que llevan su propio driver) no tienen datos crudos.

### Errores que había, comparado con el modelo de RetroBat

| Error | A qué mandos afecta | Estado |
|---|---|---|
| La cruceta declarada con los usos 0x90 a 0x93 no se podía mapear | genéricos con esa cruceta | corregido: ahora es `hat 0` |
| Home de la página Consumer salía como el botón 15 | genéricos con Home multimedia | corregido en el mapeo: `button 31` si el mando tiene 30 botones o menos |
| Back de la página Consumer no se veía | los mismos | corregido: `button 30` |
| Guide se leía como X | mandos con paquetes XInput | corregido en el mapeo |
| Una combinación soltaba los botones equivocados | mandos XInput y de Xbox One | corregido |
| El mando de Wii se dibujaba como un Classic, el Joy-Con como un Pro, y guitarra, batería, volante y palanca como uno genérico | los nombrados | corregido: un dibujo por familia |
| − y + del mando de Wii no se encendían, y C y Z se confundían | Wii | corregido |
| Se dibujaba una zona muerta del 21 % que el plugin no aplica | todos | corregido |
| Guide no se veía en el probador | mandos de AnyLink | corregido: mientras está abierto, no abre la Guía |
| El remapeo antiguo no asigna gatillos analógicos | todos | se queda igual; para eso está el asistente |
| Los dos gatillos en un solo eje Z que descansa en el centro | se sabe que existe en teoría; ningún mando confirmado | sin cambio automático; se arregla con el asistente |

**Sin un `.cfg` tuyo, ningún mando cambia de botones respecto a X13.** Un `.cfg` escrito a mano que usara el `button` de Guide de un mando XInput o el Home multimedia puede necesitar el número nuevo.

## Dibujos

`manager\pads\*.svg` son la fuente. Cada pieza que se enciende es un grupo `c_<control>` y cada una que se mueve, `s_<pieza>`. `python scripts\gen_pad_art.py` los convierte en `manager\pad_art_data.h`, que va dentro del Manager. En memoria solo está el que se ve (menos de 2,2 MB). Si uno no se puede cargar sale el genérico y, sin memoria, círculos en el sitio de cada control.
