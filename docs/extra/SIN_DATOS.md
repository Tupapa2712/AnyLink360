# Dispositivos sin datos: UGREEN Bluetooth 6.0 y Arc

Búsqueda del 26/12/2026, solo lectura. **Nada de esto se ha probado en una consola ni con el dispositivo.**
El soporte es probable: hace falta un log.

## UGREEN Bluetooth 6.0 (DGKYNG1)

El reporte no trae el VID:PID. UGREEN vende al menos dos aparatos distintos con ese nombre:

| Modelo | USB | Qué es | Fuente |
|---|---|---|---|
| CM748 (75073) "Bluetooth 6.0 Adapter" | `33FA:0012` | Adaptador Bluetooth con chip Barrot, sin firmware externo | [OEMDrivers, 33FA:0012](https://oemdrivers.com/devid/usb-vid_33fa-pid_0012) (leída) |
| BT701 "Bluetooth 6.0" | `0A12:4007`, con hub `0A12:4010` | Tarjeta de sonido USB con su propio Bluetooth. **No es un adaptador: no puede conectar mandos** | [Foro de Fedora](https://discussion.fedoraproject.org/t/ugreen-bt701-bluetooth-6-0-adapter/188126) (leída) |

Visto solo en el resumen de un buscador, sin poder abrir la página: en Linux el `33FA:0012` se presenta como "UGREEN BT6.0
Adapter", lo lleva `btusb`, y algunos Barrot mandan un byte de más tras *Read Local Extended Features*
([lista de Linux](https://lists.linaro.org/archives/list/linux-stable-mirror@lists.linaro.org/message/NGSY2THL2RIWARIX5AMY5IA3M4ZX7EAS):
error 404; [spinics 1](https://spinics.net/lists/linux-bluetooth/msg122687.html) y
[2](https://spinics.net/lists/linux-bluetooth/msg122602.html): sin respuesta). AnyLink no envía esa orden.

**Qué se hizo:** `33FA:0012` entra en la tabla de adaptadores y en el módulo de Barrot (`src\bt_chipset_generic_quirks.cpp`), sin
firmware, igual que `33FA:0010`. Otro modelo con interfaz Bluetooth normal se prueba por su clase. El BT701 no se toca.

## Arc, mando arcade (Anuak7)

Dos búsquedas y ningún resultado con VID:PID, chip ni fabricante. **No se añade ningún identificador inventado.** Queda la regla
por clase que ya había:

- Si se presenta como mando de Xbox 360, lo lee la consola.
- Si es HID, `hid_generic=1` lo admite y se ajusta con el asistente de mapeo.

## Qué mandar

Al enchufar algo que no está en las tablas sale una línea `[DIAG-NEWDEV]`, una vez por dispositivo y arranque, sin nombre ni número
de serie. También se ve en el probador de mandos (panel CRUDO, si ese jugador no tiene mando de datos crudos) y en el informe.

- UGREEN: las dos líneas `[DIAG-NEWDEV] 33FA:...` (descriptores y resultado: chip, firmware pedido y si arrancó).
- Arc: la línea `[DIAG-NEWDEV]` y el `device_report_*.txt` de Manager > Diagnóstico > Y.

## Otras fuentes consultadas en X7

- [usb.ids](http://www.linux-usb.org/usb.ids), fabricante `289b` (raphnet): qué PID son de Wii y cuáles de N64, GameCube, ratón, relé o sensor.
- [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) (zlib): botones de `289B:002B`, `002C` y `0080`, ya en `pads.db`.
- [raphnet/wusbmote](https://github.com/raphnet/wusbmote) (GPL-2.0-or-later, Raphaël Assénat): solo consultado; sin código copiado.
- lore.kernel.org contesta 403 y Reddit no se consultó: no se ha rodeado ningún bloqueo.
