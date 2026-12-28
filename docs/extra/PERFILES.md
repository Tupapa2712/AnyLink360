# Perfiles por juego (X4)

`Manager > Controles > PERFILES POR JUEGO`. Un perfil guarda solo lo que cambia en un juego; lo
demás sigue como en los ajustes globales. Se aplica solo al abrir el juego y se quita al salir.

`config.ini`: `profiles=1` (por defecto) o `0` para ignorarlos todos; `profile_notice=0` (por
defecto) o `1` para un aviso breve al cambiar. Sin archivos de perfil, todo funciona como antes.

## El archivo

`<carpeta de AnyLink>\profiles\<TitleID>.ini`, por ejemplo
`Hdd1:\Apps\AnyLink 360\profiles\4D5307E6.ini`: junto a `mappings\`, en la unidad de instalación.
Hasta 8 KB y 12 secciones de mandos. El actualizador no lo borra.

```ini
version=1
name=Halo 3

[pads]                  ; todos los mandos
button.a=b
button.lb=none
deadzone.left=15
curve.right=1
trigger.right.full=60

[type:guitar]           ; gamepad, guitar, drums, wheel o pedals
button.back=guide

[045E:02FF]             ; un modelo concreto
invert.righty=1

[kbm]                   ; teclado y ratón
mouse_sensitivity_x=70
key_a=44
```

| Clave (mandos) | Valores |
|---|---|
| `button.ORIGEN` | otro botón, o `none`. Botones: `a b x y lb rb lt rt back start l3 r3 up down left right`; `guide` solo como destino |
| `deadzone.left`, `deadzone.right` | 0 a 90 % |
| `curve.left`, `curve.right` | 0 lineal, 1 suave, 2 rápida |
| `invert.leftx`, `invert.lefty`, `invert.rightx`, `invert.righty` | 0 o 1 |
| `trigger.left.start`, `trigger.right.start` | 0 a 90 %: desde dónde empieza a contar |
| `trigger.left.full`, `trigger.right.full` | 10 a 100 %: dónde ya es el recorrido entero |

| Clave (`[kbm]`) | Valores (sin tocar nada) |
|---|---|
| `mouse_sensitivity_x`, `mouse_sensitivity_y` | 1 a 100 (50) |
| `mouse_curve` | 30 a 200 % (80): por debajo de 100 responde antes, por encima da más precisión |
| `deadzone`, `smoothing` | 0 a 40 (8), 0 a 100 (35) |
| `invert_x`, `invert_y`, `mouse_to_stick` | 0 o 1 (0, 0, 1) |
| `mousehook`, `mh_sensitivity`, `mh_invert_x`, `mh_invert_y` | 0 o 1 (0), 1 a 400 % (100), 0 o 1 |
| `key_BOTÓN`, `key2_BOTÓN` | tecla, uso HID en decimal; 0 ninguna |
| `mouse_BOTÓN` | 0 ninguno, 1 izquierdo, 2 derecho, 3 central, 4 y 5 laterales |

- En `[pads]`, los botones valen para todos los mandos; sticks y gatillos, solo para los de clase
  `gamepad`. En una guitarra o un volante esos ejes son otra cosa: hay que nombrarlos en su sección.
- Los comentarios (`;` o `#`) van en su propia línea o detrás de una sección, como arriba; no detrás de un valor.
- Una línea que no se entiende o un valor fuera de rango se salta. Un archivo vacío, con bytes nulos,
  de más de 8 KB o sin ninguna línea válida se ignora entero, con aviso en el log.

## Qué manda sobre qué

De más a menos:

1. Perfil del juego: `[VID:PID]`, luego `[type:]`, luego `[pads]`.
2. `[title:XXXXXXXX]` de los `.cfg` de `mappings\`.
3. Lo que ya era por juego: `kbm_profiles.ini`, `periph.ini` con juego, `pad_modes.ini`.
4. Global: `[global]` de los `.cfg`, `remap.ini`, `kbm.ini`, `config.ini`.
5. `pads.db`.
6. Lo que AnyLink deduce del mando.

- La zona muerta, la curva y el sentido del perfil **sustituyen** a los del `.cfg`; no se suman.
- Los botones del perfil van **detrás** del mapeo y del remapeo general: `button.a` es lo que el juego
  recibiría como A sin perfil.
- El mando virtual quita siempre un margen fijo de alrededor del 9 % en los sticks. Con
  `deadzone.*` en el perfil se compensa y vale el número escrito, también 0.

## Qué era global y qué por juego

| Ajuste | Ámbito |
|---|---|
| `mappings\*.cfg` | `[global]` y `[title:]` por juego |
| `remap.ini` | global; no se aplica por BLE ni a mandos GIP |
| `kbm.ini` / `kbm_profiles.ini` | global / por juego (12); encender el mapeo es siempre global |
| `periph.ini` | por modelo y, si se quiere, por juego |
| `pad_modes.ini` | opciones globales y modo por juego (32) |
| `exceptions.ini` | por juego: AnyLink no actúa |
| `pads.db`, vibración, guitarra, audio, Bluetooth, red | global |

## Qué no entra en un perfil

- **Turbo:** AnyLink no tiene, así que no hay nada que guardar.
- **Mapeo crudo** (botón 3 del mando = A): ya es por juego en los `.cfg`. El editor abre el asistente
  con ese juego elegido.
- **Encender teclado y ratón, y el ajuste predefinido:** siguen siendo globales, para que un perfil no
  active nada que esté apagado.
- **Modo guitarra, stick a cruceta, vibración, calibración de volantes, modo Emulador:** tienen su
  propio ajuste, y varios ya son por juego.

## Cambio de juego

- El perfil se lee del disco en el hilo principal del plugin, entero, y se publica de una vez: un
  informe usa siempre un perfil completo.
- Al cambiar, lo que estuviera pulsado no cuenta hasta que se suelte, y sticks y gatillos quedan en
  reposo 250 ms.
- Log: `[PROFILE]` con el juego, las secciones y las líneas saltadas. Un perfil dañado sale como error.
- No se aplica nada con `cloud_gaming_mode=1` ni en un arranque seguro.
- Restablecer de fábrica borra los perfiles.

## Editor

- La lista enseña el ID y el nombre. A abre, X copia a otro juego, Y (dos veces) borra.
- **Perfil nuevo:** los juegos vistos, el último abierto primero. El juego que se crea "desde el actual"
  es ese: con el Manager abierto, el título activo es el propio Manager. También se puede escribir el ID.
- **Nombre:** no se puede leer del juego de forma fiable. Se propone el que tenga en
  `kbm_profiles.ini` y, si no, se escribe.
- Izquierda y derecha cambian un valor; X lo devuelve al global. Entre paréntesis, lo que llega de una
  sección más general. Se guarda solo.
- **Probar (Y):** todo lo que se pulse va a la vista previa. B mantenido un segundo, o 30 s sin tocar
  ningún botón, y se vuelve al editor.
- La vista previa usa el mismo código que el plugin. **No incluye** el remapeo general, los ajustes de
  volante ni el `[title:]` de ese juego. No hay vista previa para mandos GIP (Xbox One por AmpJack) ni
  para teclado y ratón.
- Cada guardado escribe un archivo aparte y lo cambia de sitio: un apagón deja el perfil de antes o el
  nuevo, nunca uno a medias.
