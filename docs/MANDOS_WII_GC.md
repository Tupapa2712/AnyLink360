# Mandos de Wii, Wii U Pro y GameCube

**Nada de esto se ha probado en una consola.** "Hecho" quiere decir que está en el código y que las pruebas del PC pasan.

## La Xbox 360 y los sensores de movimiento

**La consola no sabe leer el movimiento, pero no hace falta que sepa.** El Wii Remote manda su acelerómetro dentro de los mismos informes de Bluetooth que los botones, y AnyLink los lee.

- **Juegos de Xbox 360 y Xbox clásica:** no tienen ninguna entrada para movimiento de mando. AnyLink solo puede convertirlo en algo que ya entienden: agitar pulsa un botón e inclinar mueve un stick. Viene apagado.
- **Emuladores:** pueden pedir los datos del acelerómetro a AnyLink ([API_EMULADORES.md](API_EMULADORES.md)). HarissaCube hoy no lo hace: solo lee el mando de Xbox, así que recibe el botón de agitar.
- **Apuntar a la pantalla:** no funciona. Necesita la cámara infrarroja y una barra de sensores; ver "Pendiente".

## Qué funciona

"Antes" es el commit `40d4c0e`.

| Función | Antes | Ahora | Dónde |
|---|---|---|---|
| Wii Remote (`-01` y `-01-TR`) por Bluetooth | botones; siempre suponía un Nunchuk | hecho | `src/bt_hid.cpp` `InferProfileFromName`, `HandleHidIntrData`; `src/wii_ext.h` `WiiNative_Decode` |
| Saber qué extensión hay (registro `0xA400FA`) | no | hecho | `src/wii_ext.h` `WiiExt_FromId`, `WiiLink_OnId` |
| Nunchuk | stick calibrado y botones | además, su acelerómetro | `WiiNunchuk_Decode`; `src/wii_calib.h` |
| Classic Controller y Classic Controller Pro | se leían como Nunchuk | hecho, formatos de 6 y de 8 bytes | `WiiClassic_Decode` |
| Extensión desconocida (guitarra, tabla, MotionPlus...) | se leía como Nunchuk | se ignora y se anota su identificador | `WiiLink_IgnoreExt` |
| Poner y quitar la extensión sin apagar | no | hecho | `WiiLink_OnStatus` (informe `0x20`) |
| Volver a pedir los informes después de un `0x20` | no; el mando se quedaba callado | hecho | `WiiLink_Next` (`0x12`) |
| Batería | no se leía | la del informe de estado, al conectar y cada 10 minutos | `WiiLink_OnStatus` |
| LED de jugador y vibración | hecho | igual; las órdenes nuevas conservan el motor en marcha | `ServiceSlotRumble`, `WiiLink_Next` |
| Wii U Pro Controller (`057E:0330`) | no se reconocía por su nombre | hecho: informe `0x3D`, sticks de 12 bits, L3, R3 y batería | `WiiUPro_Decode` |
| Posición vertical y horizontal | solo vertical | hecho | `src/pad_modes.cpp` `PadModes_ApplyWii` |
| Acelerómetro con la calibración del mando | no | hecho | `WiiAccel_ParseCal`, `WiiAccel_Mg` |
| Agitar e inclinar | no | hecho, con umbral, margen de salida y opción de apagarlo | `WiiMotion_Shake`, `WiiMotion_Tilt` |
| Adaptador de GameCube `057E:0337` | solo el primer puerto con mando | los cuatro puertos, cuatro jugadores | `src/gc_ports.h`; `src/usb_hid.cpp` `DecodeGameCubePorts` |
| Vibración de GameCube | solo el primer mando | por puerto | `GcPorts_RumbleMask`; `src/rumble_proto.h` |
| WaveBird | botones | hecho; no tiene motor | `GcPorts_Update` |
| Centro de los sticks y reposo de los gatillos | fijo | se aprende al conectar cada mando | `GcPorts_Calibrated` |
| Modo Emulador | no | hecho; HarissaCube | `src/pad_modes.cpp` `kProfiles` |
| Datos nativos para emuladores | no | hecho | [API_EMULADORES.md](API_EMULADORES.md) |

**Si no se identifica la extensión**, los datos se leen como antes. Mientras se identifica, también.

**GameCube:** el primer mando que se conecta ocupa el sitio de siempre. Los demás entran detrás y nadie cambia de jugador cuando otro enchufa o quita el suyo. Con dos adaptadores, el segundo solo da un jugador. La vibración necesita los dos cables USB del adaptador.

## Modos

| Modo | Qué hace |
|---|---|
| Automático (de fábrica) | Xbox en todo, y Emulador solo en los títulos que AnyLink conoce |
| Xbox | el mando sale siempre como uno de Xbox 360 |
| Emulador | usa el perfil del emulador; en un título desconocido, el de HarissaCube |

Se elige en el Manager, en general y para cada juego. Solo afecta a los mandos de Wii, Wii U Pro y GameCube.

### Perfil de HarissaCube (Title ID `43584231`)

Comprobado en su código: `harissacube.vcxproj`, `xex.xml` y los mapas por defecto de `core\hw\cx_padmap.cpp`. Si cambias los controles dentro del emulador, el perfil deja de coincidir.

| Sale como | Wii vertical o con Nunchuk | Wii horizontal | Classic y Wii U Pro | GameCube |
|---|---|---|---|---|
| A | A | 2 | B | A |
| B | agitar el Nunchuk | — | A | B |
| X | 1 | 1 | Y | X |
| Y | 2 | A | X | Y |
| LB | C | B | ZL | — |
| RB | agitar el mando | agitar el mando | ZR | Z |
| LT | Z | − | L | L |
| RT | B | — | R | R |
| L3 | − | — | − o L3 | — |
| R3 | HOME | HOME | HOME o R3 | — |
| START | + | + | + | START |
| BACK (menú del emulador) | − y + | − y + | − y + | Z y START |
| Guide | HOME y + | HOME y + | HOME y + | — |

Sin extensión, el emulador espera el mando en horizontal, y así sale en Automático. Los sticks compensan la zona muerta que resta el emulador.

**Añadir otro emulador** es añadir una fila a `kProfiles` con su Title ID y sus tablas. No hay que tocar nada más.

## Ajustes

`pad_modes.ini`, junto al plugin. El Manager los cambia todos.

| Clave | Valores | De fábrica |
|---|---|---|
| `mode` | 0 automático, 1 Xbox, 2 Emulador | 0 |
| `orientation` | 0 automática, 1 vertical, 2 horizontal | 0 |
| `shake` | 0 apagado; si no, 1 + botón de XInput (13 = A, 14 = B, 15 = X, 16 = Y, 17 = LT, 18 = RT) | 0 |
| `shake_level` | 1 suave, 2 normal, 3 fuerte | 2 |
| `tilt` | 0 apagado, 1 encendido, 2 invertido | 0 |
| `emulator_shake` | 0 o 1 | 1 |
| `known_base` | 0 o 1, ver [MAPEO_MANDOS.md](MAPEO_MANDOS.md) | 1 |
| `new_pad_notice` | 0 o 1 | 1 |
| `title.XXXXXXXX` | 1 Xbox, 2 Emulador | — |

## Pendiente

- **MotionPlus.** Necesita iniciarse aparte y ocupa el sitio de la extensión: hay que ponerlo en un modo de paso y turnar sus datos con los del Nunchuk. Un fallo ahí deja al mando sin extensión. Los campos están reservados en la API.
- **Cámara infrarroja.** Necesita varias escrituras más y otro modo de informe, que deja menos sitio a la extensión, además de una barra de sensores. Campos reservados.
- **Adaptadores de GameCube en modo PC** (Mayflash y similares con chip DragonRise, `0079:1843`, `0079:1844` y `0079:1846`). Mandan 9 o 10 bytes por mando y siguen como hasta ahora, por el camino general. Para tratarlos aparte hace falta un informe de dispositivo real: se crea en el Manager. En el interruptor "Wii U" usan `057E:0337` y sí tienen lo de arriba.
- **Guitarras y Balance Board como extensión.** Se identifican y se ignoran.
- **Vertical en HarissaCube sin Nunchuk:** hay que elegirlo a mano en la posición del mando.

## Fuentes

WiiBrew (Wiimote y Extension Controllers), `hid-wiimote` de Linux (GPL, solo hechos) y SDL (`SDL_hidapi_wii.c`, `SDL_hidapi_gamecube.c`, zlib). Lo que se usa del protocolo consta en al menos dos de ellas. De HarissaCube (GPL-2.0-only) solo se toman hechos.
