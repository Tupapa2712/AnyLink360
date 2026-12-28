# Juego en la nube y dashboards (extra X9A)

Nada de lo nuevo está probado en consola. Cada afirmación dice de dónde sale.

## 1. Qué hacen GodStix y NexusPlay

**El juego se ejecuta en la consola; no es vídeo.** En el registro de una sesión real de GodStix, el título en marcha fue `0x5454084E`, el identificador de un juego comercial. Con vídeo, el título seguiría siendo el del reproductor. La idea del autor (un DVD virtual con los datos desde la nube) encaja con esto, con el nombre `GsNetIso` y con lo que dice NexusPlay: jugar "sem precisar realizar downloads completos". Que se monte como disco no está demostrado.

| Pieza | Base e imagen | Título | Qué se ve en su cabecera o su registro |
|---|---|---|---|
| GodStixStore.xex | 0x82000000 | 05AB81F0 | La tienda |
| GodStixTools.xex | **0x91D00000**, 0x10A000 | plugin | Misma dirección que AnyLink; importa kernel, xam y red |
| GsNetIso.xex | 0x91600000, 0x13000 | plugin | Importa kernel, xam y red |
| NexusPlay default.xex | aplicación | FFFE4E50 | Red y HTTP |
| NexusLink.xex | 0x91600000, 0x7F000 | plugin | Se carga con NexusPlay ya abierto. Salas y System Link, no el juego |

`GsNetIso` y `NexusLink` comparten base entre sí, no con AnyLink. Solo se leyeron cabeceras y registros: ningún programa se descifró ni se ejecutó.

### 0xFFFF011D es DashLaunch

La 5.3 lo tomó por "el juego en la nube". Sale en el registro de una consola sin GodStix, entre dos pasos por Aurora, y Omni 360 lo trata como DashLaunch (dato público de JustGillin/omni360, sin copiar código). Por eso, en modo normal, abrir DashLaunch ponía en pausa la Guía, el HUD y la voz como si fuera una sesión de nube.

## 2. Qué comparten con AnyLink

| Recurso | Estado |
|---|---|
| Dirección 0x91D00000 | Solo con GodStixTools. Que no puedan cargar juntos es una suposición. Mover AnyLink a 0x91B falló (E1, E4B), así que la dirección no lo explica todo |
| Ganchos | AnyLink toca xam (mandos, Guía), hud.xex y el kernel. Cuáles pone la nube: desconocido |
| Memoria del sistema | La de AnyLink está medida; la de la nube, no |
| Red | Los ganchos de red de AnyLink solo existen con USB Ethernet, Wi-Fi USB o móvil por USB activados |
| Cambio de título | Es el momento de los cortes: pantalla negra al entrar y anillo rojo al salir |

## 3. Qué apagado hace que E2 entre

E2 es `safe_mode=1`, lo mismo que `cloud_gaming_mode=1`. No arranca parches de kernel, Wi-Fi USB, AmpJack, mandos virtuales, panel de la Guía, captura MEC ni voz.

| Ensayo | Qué cambia | Resultado |
|---|---|---|
| E2 | Todo lo anterior apagado al arrancar | **Entra** |
| E3KP | Solo sin parches de kernel | Falla, anillo rojo |
| E10 | Sin AmpJack, con MEC | Negro |
| E4A | Sin AmpJack ni MEC, con mandos y Guía | Entró una vez; después, negro |
| E5, E6, E7 | AmpJack a medias | Negro |
| E2b y 2247 | Todo iniciado y pausa al entrar en la nube | Negro |
| E8, E9 | Apagar AmpJack o MEC al entrar en la nube | Luz roja |
| E1, E4B | Base 0x91B | Falla |

Lo que se puede deducir:

- Apagar solo los parches de kernel no basta (E3KP).
- Apagar solo AmpJack no basta: con MEC activa sigue en negro (E10).
- Con AmpJack y MEC apagados todavía queda algo que estorba (E4A). Una causa se aisló: el gancho de lanzar títulos, `xam@421`. No se sabe si es la única.
- **Ceder con la consola en marcha está en contra de los datos** (E2b, 2247, E8, E9). La decisión tiene que tomarse al arrancar.

Lo que no se puede deducir: si los parches de kernel, los mandos virtuales o la Guía sin `xam@421` estorban por separado. E2 con una sola pieza de más nunca se probó.

## 4. Demostrado, supuesto y desconocido

| | |
|---|---|
| **Demostrado** (registro o cabecera) | El título en marcha es el del juego. GodStixTools y AnyLink comparten dirección. NexusLink se carga en marcha. E2 entra y los perfiles de la tabla fallan. FFFF011D aparece sin GodStix |
| **Supuesto** | Los archivos llegan por red como un disco montado. Lo que choca son los ganchos de AmpJack, MEC y `xam@421` |
| **Desconocido** | Causa del anillo rojo al salir. Qué engancha la nube. Si NexusPlay necesita lo mismo que GodStix. Títulos de Series 360 y Nexus |

## 5. Lo que cambia

**El interruptor se queda.** Quitarlo pediría ceder en marcha, que acabó en negro o en luz roja, o arrancar siempre sin AmpJack, audio ni mandos virtuales, que se lo quitaría a todos. No hay automático que detecte la nube antes de arrancar.

`cloud_gaming_mode`:

- `0`: arranque normal, como hasta ahora.
- `1`: siempre. Mismo perfil y misma detección de sesión que antes; lo compara `test_cloud_session`.
- `2`: **una vez**. El próximo arranque es exactamente el de `1` y, cuando lleva unos segundos estable, el ajuste vuelve a 0. Así no hay que volver al Manager a apagarlo. Si el arranque se corta antes, se conserva. La 5.3 lee un 2 como "siempre".

`cloud_test` (0 por defecto): solo cuenta en un arranque Cloud y añade una pieza. 1, parches de kernel; 2, mandos virtuales; 3, panel de la Guía sin `xam@421`. En modo "una vez" también vuelve a 0.

En el Manager: Configuración > Modo Cloud, con la explicación, los dos ajustes y qué arranque es este.

### Fin de sesión (solo arranque normal)

La sesión empieza en `05AB81F0` o `FFFE4E50`, y con DashLaunch solo si está cargado GsNetIso, GodStixTools o NexusLink. Termina en:

1. Un dashboard conocido: Aurora, el oficial, Freestyle (`F5D2xxxx`), XeXMenu (`C0DE9999`, `FFFF0055`) u Omni 360 (`FFFF0360`).
2. El título que había al arrancar la consola o al quedar estable. Cubre Series 360, Nexus y cualquier otro sin conocer su número.
3. El título desde el que se abrió la nube.

Un juego comercial, la tienda o el emulador de Xbox nunca cuentan como dashboard. Un título desconocido mantiene la sesión: puede ser un paso del propio servicio. Al terminar siguen los 12 s de espera de `cloud_exit_safe`.

## 6. Dashboards y otros plugins

| Dashboard | Convivencia |
|---|---|
| Aurora | La de siempre |
| Omni 360 | Su Guía y la de AnyLink se encadenan si el gancho lo permite. Input Bridge engancha 15 s después y solo con un mando de PC; si ve instrucciones que no conoce, se aparta él |
| Series 360 | Con `guia360`, igual: encadenar o ceder. Su propia ayuda dice que no convive con la guía de Aurora |
| Freestyle | Sin plugin propio que choque; ahora termina la sesión de nube |
| Nexus | `NexusPlugin` toca la Guía: encadenar o ceder |

AnyLink ya encadenaba los saltos de 16 bytes y no tocaba los de 4. Lo nuevo es que lo dice: una línea `[DASH]` por arranque, con el dashboard de `launch.ini`, y si la Guía y los mandos son solo de AnyLink, compartidos, cedidos o enganchados encima, y por qué módulo. Solo hay aviso en pantalla si AnyLink se queda sin panel o sin mandos.

Estar en `launch.ini` no hace ceder nada: hoy esas combinaciones funcionan para usuarios que lo han contado, y ceder por el nombre les quitaría el panel. Para elegir a mano ya están el panel de la Guía y el mando virtual en el Manager.

**Stealth servers.** Revisados los puntos de contacto. Si enganchan la misma función con 16 bytes, AnyLink llama después a la suya; si es una rama de 4 bytes, no la toca. Al retirar un gancho solo se restaura si los bytes siguen siendo los de AnyLink. En red no hay ganchos con USB Ethernet y Wi-Fi USB apagados. No se ha probado con ninguno concreto.

## 7. La prueba que decide

Una por una, con la consola **apagada del todo** entre pasos. Si algo falla, no se repite: se apunta y se pasa a la siguiente.

- **A.** Modo Cloud UNA VEZ, prueba NADA. Reiniciar, abrir el juego en la nube. Tiene que entrar: es E2. Al acabar, apagar del todo sin volver al dashboard.
- **B1.** Igual, con prueba MANDOS.
- **B2.** Igual, con prueba PARCHES USB.
- **B3.** Igual, con prueba PANEL GUÍA.

Las piezas de B que entren dos veces cada una son candidatas a seguir encendidas en el modo Cloud de otra versión. AmpJack y MEC no están en la lista: E10 y E5 a E7 ya fallaron.

En el registro, busca `[NUBE]`:

```
[NUBE] arranque en modo Cloud (una vez), prueba=mandos virtuales; sin iniciar: parches de kernel, Wi-Fi USB, AmpJack, ...
[NUBE] inicio: 0x05AB81F0 desde 0xF5D10000, titulo de la nube, modulos=GsNetIso.xex, prueba=mandos virtuales; ...
[NUBE] sigue: 0x05AB81F0 -> 0x5454084E, modulos=GsNetIso.xex.
```

En un arranque normal sale también el final, por ejemplo `[NUBE] fin: 0xF5D20000, dashboard conocido; duro 640 s.`
