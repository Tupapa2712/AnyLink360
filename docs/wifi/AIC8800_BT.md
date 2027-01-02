# Bluetooth del AIC8800D80

Cómo arranca y qué hace AnyLink. **Sin verificar en consola.** Fuente de los hechos:
[radxa-pkg/aic8800](https://github.com/radxa-pkg/aic8800), commit `d0b8883c`, carpetas `aic_load_fw`,
`aic_btusb` y `fw`. Su licencia está sin aclarar (`docs/LICENCIAS_v6.md`): aquí se resume con palabras
propias y el código de AnyLink se ha escrito desde estos hechos. El firmware no está en el repositorio;
desde W9 va en el paquete (licencia sin aclarar).

## Identidades USB

| VID:PID | Qué es |
|---|---|
| A69C:5721 y similares | Unidad USB con el instalador de Windows. La expulsa `usb_modeswitch` (W1) |
| A69C:8D80, A69C:8D40 | ROM de arranque. Una interfaz de fabricante (FF). **Sin Bluetooth ni Wi-Fi** |
| A69C:8D81, A69C:8D41 | Firmware en marcha: interfaz 0 HCI, 1 SCO, 2 Wi-Fi |
| 368B:8D81 | Lo mismo en algunas marcas (un parche de Radxa lo cita para el Cudy WU900). También hay unidades USB con ese ID (#38) |

El Bluetooth y el Wi-Fi son el mismo dispositivo y comparten la carga: **hace falta aunque `wifi=0`**.

## Archivos

Van en el paquete de AnyLink y el Manager o el instalador los dejan, con el resto del firmware, en
`Apps\AnyLink 360\firmware\`. También valen copiados a mano en `Usb:\AnyLink\firmware\aic8800\` o
`Hdd:\AnyLink\firmware\aic8800\` (raíz de la unidad). Se miran primero las carpetas `AnyLink\...` y
después las de `Apps` (`Usb:` a `Usb3:` y `Hdd:`); gana la más completa y, a igualdad, la primera.

| Archivo | Bytes | Destino |
|---|---|---|
| `fw_patch_table_8800d80_u02.bin` | 1384 | tabla: direcciones y ajustes |
| `fw_adid_8800d80_u02.bin` | 1708 | 0x201940 (lo dice la tabla) |
| `fw_patch_8800d80_u02.bin` | 32700 | 0x1E0000 (lo dice la tabla) |
| `fw_patch_8800d80_u02_ext0.bin` | 16136 | 0x20B43C (lo dice la tabla) |
| `fmacfw_8800d80_u02.bin` | 358072 | 0x120000 |
| `fmacfw_8800d80_h_u02.bin` | 358640 | 0x120000, en los chips "H" |
| `fw_patch_table_8800d80_u02_mcu1.bin` | 984 | tabla, MCU 1 |
| `fw_patch_8800d80_u02_mcu1.bin` | 25300 | 0x1E0000, MCU 1 |
| `fmacfw_8800d80_u02_mcu1.bin` | 327037 | 0x120000, MCU 1 |

Cada chip usa un juego: normal, "H" o MCU 1 (este con el mismo `fw_adid`). Lo más cómodo es copiar los nueve. Los tamaños son los del
commit citado, solo como referencia: otra versión puede medir otra cosa. Los archivos con `ext` los pide
la tabla: si una versión pide `ext1`, también hace falta.

De dónde salen: carpeta `src/USB/driver_fw/fw/aic8800D80/` de ese repositorio. No se ha comprobado que el
CD o el instalador de Windows del adaptador los lleve sueltos y con esos nombres.

Variantes del chip (registro 0x40500000, bits 16 a 23): revisiones U02, U03 y U04 usan los archivos `u02`;
con los bits 6 y 7 a 1 es un chip H. La U01 usa otros nombres y direcciones que no están en el
repositorio: AnyLink no la toca y lo dice.

**MCU de revisión 1** (bit 25 a 0 en ese registro): el firmware principal normal no le cabe (falla en 0x170400,
según las incidencias 58 y 79 de [shenmintao/aic8800d80](https://github.com/shenmintao/aic8800d80)). Usa el juego
del SDK V3 de la rama `legacy-mcu1`, que allí se llama igual sin `_mcu1`. Antes de enviar nada se pone a 1 el bit 0
de 0x40100020 y, si los 16 bits bajos del registro son 0x8820, 0x40500010 = 2 y el byte bajo de 0x40506024 = DFh.
Solo lleva dos ajustes: +0xB4 = F3010000h y +0x170 = 2.
 **Fuera de esta fase:** AIC8800D80X2 (368B:8D90 y 8D92, otros
archivos y dirección), AIC8800D80N y AIC8800DC, que además cargan parches por HCI.

## Configuración USB

**No se envía GET ni SET_CONFIGURATION a la ROM.** El USBD del kernel 17559 ya la pone al enumerar, antes de avisar
a los drivers (visto en su código), y el driver de Linux tampoco la repite. AnyLink la repetía y en consola la ROM
contestaba por control pero rechazaba todos los envíos. Sin repetirla, el adaptador del autor funciona (28/12/2026,
build `20261227-2335+ee4ffa82`). Solo queda como último recurso si la ROM no contesta. En 8D81 tampoco se repite: reiniciaría los endpoints del Wi-Fi y del Bluetooth.

## Mensajes

Por los endpoints bulk de la interfaz FF, a alta velocidad. Todo en little-endian.

- Hacia el chip: 2 bytes de longitud (total menos 4), tipo `11h`, un 0, 4 bytes de relleno, y el mensaje:
  número, destino (1), origen (100), longitud de parámetros y parámetros.
- Desde el chip: longitud, tipo, un byte, mensaje igual pero con 4 bytes de relleno antes de los
  parámetros. Una lectura puede traer varios paquetes; los de datos se saltan.

| Número | Uso | Respuesta |
|---|---|---|
| 0400h | leer una palabra (dirección) | 0401h: dirección y valor |
| 0402h | escribir una palabra | 0403h |
| 040Bh | escribir un bloque: dirección, tamaño y siempre 1024 bytes de datos | 040Ch: estado |
| 040Dh | arrancar: dirección y tipo (1 = normal) | no se espera |

## Secuencia

1. Leer 0x40500000 y elegir la variante.
2. Leer la tabla: 16 bytes de firma `AICBT_PT_TAG` y entradas con nombre (16), tipo, número de pares y
   pares dirección-valor. Los tipos usados: 0 datos de carga, 1 a 5 ajustes, 6 texto de versión.
3. Enviar `fw_adid`, `fw_patch` y los `ext` a las direcciones de la entrada 0.
4. Escribir los pares de la tabla en orden: de la entrada 0 solo los cuatro primeros, y la 6 no. En la 3
   (modo Bluetooth) los nueve primeros valores los pone el driver. Tras la 4, 100 ms.
5. Enviar el firmware principal a 0x120000 y leer de su cabecera dónde están su configuración
   (+0x198), la lista de ajustes (+0x1A0), la versión (+0x1C) y, si es posterior a 0x06090100, la zona de
   la lista (+0x1A4). Escribir ahí tres ajustes.
6. Arrancar en 0x120000. El dispositivo se va del bus y vuelve como 8D81.

Con los archivos citados son 560 comandos y unos 409 KB.

En 8D81 **el Bluetooth es HCI estándar** (E0/01/01: comandos por EP0, eventos por interrupción, ACL por
bulk) y no descarga nada más. Por eso no hace falta ninguna regla de "HCI de fabricante".

## Qué hace AnyLink

- `src/wifi/aic8800/aic_fw_loader.*`: mensajes, tabla y secuencia, sin USB. **Es el único cargador:** el
  driver Wi-Fi de W5 parte de él (`Aic_ReadWord`, `Aic_WriteWord`, `Aic_Load`).
- `src/wifi/aic8800/aic_usb_boot.*`: reclama la ROM (solo A69C:8D80 y 8D40, interfaz FF) y hace la carga
  en un hilo propio que solo existe mientras hay una ROM conectada.
- `src/bt_chipset_aic.cpp`: carpetas de firmware y módulo de chipset `aicsemi` para 8D81, 8D41 y
  368B:8D81.
- `usb_combo_owner`: regla para 368B:8D81. Sus interfaces E0/01/01 y FF dejan de tratarse como
  almacenamiento; la de almacenamiento sigue rechazada y va al cambio de modo.

**Antes de escribir nada en el chip** se comprueban y leen enteros todos los archivos. Si falta uno o está
dañado (página web, cortado, de otro chip, disco que falla), la ROM queda intacta. No se puede detectar
un cambio de bytes dentro de un archivo con formato correcto.

- **Falta firmware:** 20 s de margen por si la unidad tarda en montarse; después, aviso, log y Manager con
  la carpeta. Se vuelve a mirar cada 10 s durante 5 minutos, o con la verificación de firmware del Manager.
- **Falla la carga:** se para, sin reintentar. Hay que reconectar el adaptador. Tres cargas fallidas por
  arranque; las correctas tienen un tope de tres seguidas en un minuto.
- **USB que no termina una transferencia:** cancelación y, si tampoco acaba, cuarentena hasta reiniciar.
- `usb_modeswitch=0` y el modo seguro apagan también esta carga.
- Ya conectado al cargar el plugin: se reenumera solo si es el único dispositivo de su controlador y
  nadie lo usa; si no, el log pide reconectarlo.

Sin `ANYLINK_WIFI_AIC=1` nada de esto se compila. Los `.bat` lo activan; para quitarlo:
`set ANYLINK_WIFI_AIC=0` antes de compilar.

## Límites conocidos

- Reinicio de la consola sin cortar la corriente del USB: el adaptador puede seguir como 8D81. AnyLink lo
  usa tal cual, sin recargar. Linux en ese caso lo manda de vuelta a la ROM.
- Un 368B:8D81 en marcha que ya estaba conectado antes de cargar el plugin se usa si la búsqueda en frío
  puede leer sus interfaces y una es Bluetooth. Si de verdad está en modo almacenamiento junto a otras
  unidades USB, se sigue apartando para no tocar esas unidades: hay que desenchufarlo y volver a enchufarlo.
- La convivencia con tráfico Wi-Fi está sin probar en consola: [AIC8800_WIFI.md](AIC8800_WIFI.md).
