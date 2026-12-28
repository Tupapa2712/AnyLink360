# Mantenimiento de enlaces BLE (6.0)

Idea de mantener los enlaces BLE: fork de HG-ERIK; reimplementado desde la especificación.
No se ha copiado código de ese fork (no tiene licencia). Fuentes: Bluetooth Core
Specification, Vol 3 Part A §4.20-4.21 (señalización L2CAP LE), Vol 3 Part F (ATT) y
Vol 4 Part E §7.8 (comandos y eventos LE).

**Nada de esto está verificado en consola.**

- Lógica pura: `src/ble_link_policy.h`. Pruebas: `tests/host/test_ble_link_maint.cpp`.
- Petición de parámetros por L2CAP (CID 0x0005) y por el evento LE 0x06.
- Respuestas ATT a indicaciones, Exchange MTU y peticiones del mando.
- `ble_bonds.bin`: hasta 16 emparejamientos con CRC-32. Contiene claves (LTK): no compartirlo.
- Watchdog de 20 s si GATT no queda listo y lectura tras 10 s sin tráfico (`ble_keepalive`).
  Que sin ella algunos mandos corten con reason 0x22 es un dato del autor del fork, sin comprobar.
- "FORGET BT" borra también los emparejamientos BLE.
