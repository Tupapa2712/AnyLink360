# Puente con la red de la consola

Primera parte: hechos del kernel retail **17559** que usa la pila de red. Segunda: el diseño de AnyLink.
**Sin verificar en consola** lo que hace AnyLink con ellos.

Procedencia: los hechos se tomaron leyendo el soporte USB Ethernet que ya lleva AnyLink, obra de
[proferabg (CUsbEnet)](https://github.com/proferabg/CUsbEnet) y
[marcusisdahl (NetUsb360)](https://github.com/marcusisdahl/NetUsb360), GPL-2.0-only. Aquí solo hay números,
formatos y comportamiento, contados con palabras propias. `src/wifi/` y `src/nic_arbiter.*` se escribieron
desde este documento, sin volver a abrir ese código (ver "Comprobación de licencia").

## Hechos

### Puntos de entrada de `xboxkrnl.exe`

Un "cliente" es quien usa la red: la pila XNet del título o del sistema (y, en devkits, el depurador).

| Ordinal | Función | Argumentos | Devuelve |
|---|---|---|---|
| 513 | NicSetUnicastAddress | interfaces, puntero a MAC, índice (distinto de 0: MAC del título; 0: la alternativa) | nada |
| 514 | NicAttach | petición (0x1C bytes), puntero donde deja el cliente | nada |
| 515 | NicDetach | cliente | nada |
| 516 | NicXmit | cliente, cola, trama, longitud, marca de fin de envío | nada |
| 517 | NicUpdateMcastMembership | cliente, puntero a MAC, 1 añadir o 0 quitar | NTSTATUS |
| 518 | NicFlushXmitQueue | cliente | nada |
| 520 | NicGetLinkState | interfaces | bits de enlace |
| 521 | NicGetStats | interfaces, contadores (0x5C bytes) | nada |
| 522 | NicGetOpt | cliente, opción, valor, puntero a longitud | NTSTATUS |
| 523 | NicSetOpt | cliente, opción, valor, longitud | NTSTATUS |

Las diez van con argumentos en registros, como cualquier función C en PowerPC.

### Interfaces

Máscara de bits: 0x01 puerto Ethernet de la consola, 0x02 adaptador inalámbrico oficial, 0x08 Ethernet
por USB, 0x10 depurador. La palabra de 32 bits en `0x81A86C2C` dice qué interfaces pide la pila de red;
en retail vale 0x03. Sin el bit 0x08 la pila no pregunta por esa interfaz.

### Datos en memoria

- `0x801864B8`: estado del puerto Ethernet interno. Desplazamientos: +0x00 cabeza de la lista doble de
  clientes; +0x0C MAC del título; +0x12 MAC alternativa; +0x18 doce entradas de multicast de 8 bytes
  (contador de 16 bits y MAC). Un contador 0 es una entrada libre.
- Cliente, 0x58 bytes: +0x00 enlace en esa lista; +0x08 a +0x1F, datos del inalámbrico oficial; +0x20
  petición en uso; +0x3C copia de la petición original.
- Petición, 0x1C bytes en palabras de 32 bits: interfaces, filtro de recepción, contexto, función de
  trama recibida, función de envío terminado, función de cambio de enlace, y una palabra sin identificar.
- Filtro de recepción: el bit *n* pide las tramas de clase *n*: 0 promiscuo, 1 para la MAC del título,
  2 para la alternativa, 3 multicast, 4 difusión. La pila retail usa 0x1A (1, 3 y 4); el depurador, 0x14.
- Funciones del cliente (el primer argumento es siempre su contexto): recibida (trama, longitud,
  interfaz, clase); terminada (marca del envío); enlace (sin más argumentos: el cliente pregunta luego
  con NicGetLinkState).
- Contadores: bytes enviados (64 bits), bytes recibidos por clase (5 de 64 bits), tramas enviadas, tramas
  recibidas por clase (5), y cinco de errores.
- Bits de enlace: 0x1 activo, 0x2 100 Mbps, 0x4 10 Mbps, 0x8 dúplex completo, 0x10 semidúplex, 0x20
  inalámbrico, 0x40 1 Gbps, 0x10000 negociación terminada, 0x20000 control de flujo.
- Opciones: 0x2EE0 a 0x2EFF, registros del PHY; 0x2F00, MAC física de la tarjeta (6 bytes).

### Comportamiento

- NicXmit puede llegar en DISPATCH_LEVEL. La trama solo es válida durante la llamada, y su fin se avisa
  **una vez y siempre**, también si se descarta. Avisar dentro del propio NicXmit colgó la consola con el
  emulador de Xbox clásico: el aviso debe salir después, desde un DPC.
- El puerto interno entrega las tramas en DISPATCH_LEVEL y sin candados propios tomados.
- La función de cambio de enlace debe llamarse en PASSIVE_LEVEL (en DISPATCH cuelga la consola en
  XeUnshackle y ABadAvatar, #59) y no a la vez que se entregan tramas a ese cliente.
- El cliente puede llamar a NicAttach o NicDetach desde esa función.
- Tras NicDetach la memoria del cliente se libera: antes hay que haber terminado de usarlo. Entre medias
  sigue en la lista del kernel, así que un recorrido simultáneo puede volver a cogerlo (#59).
- Los clientes creados antes que la interfaz se encuentran recorriendo la lista. Hay que atender a todos.
- Al adoptar un cliente se le añade el bit 0x08 en sus dos peticiones; al soltarlo, se quita.
- El trabajo USB va en la CPU 2. En un KDPC (28 bytes) el byte 3 elige CPU, sumando 1 a su número.
- El KEVENT real ocupa 16 bytes, más que el del SDK.
- El IRQL actual es el byte 0x18 del bloque de la CPU, al que apunta `r13`.

## Diseño de AnyLink

```
hilo del Wi-Fi (PASSIVE)        net_bridge_core            kernel y XNet
 driver -> WifiCore -> Receive -> cola RX (64) -> DPC en CPU 2 -> función de trama recibida
 driver <- WifiCore <- PopTx   <- cola TX (64) <------------------ NicXmit
                                  cola de avisos (256) -> DPC ---> función de envío terminado
 Service: elige interfaz, adopta clientes y avisa del enlace -----> función de cambio de enlace
```

| Archivo | Qué hace |
|---|---|
| `src/nic_arbiter.*` | Dueño único de los diez puntos y del turno (nadie, USB Ethernet, Wi-Fi). No depende de ninguno de los dos |
| `src/wifi/net_prefer.h` | Quién debe tener la red. Cabecera pura |
| `src/wifi/net_bridge_core.*` | Colas, clientes, direcciones y estado del enlace. Sin kernel: se prueba en host |
| `src/wifi/net_bridge.*` | Lo anterior sobre el kernel 17559: candado, DPC, evento, lista de clientes |
| `src/wifi/net_loopback.*` | Red simulada: DHCP, ARP y ping. Sin kernel |
| `src/wifi/wifi_thread.*` | El hilo del Wi-Fi y la conexión con `WifiCore` |

**Un solo gancho por punto.**

- Con `wifi=0`, modo seguro o `cloud_gaming_mode=1`, el árbitro no hace nada: `usb_enet` instala sus
  propios ganchos con la misma función de siempre y nadie más toca esos puntos.
- Con `wifi=1`, el árbitro instala los diez una vez, cuando los pide el primero de los dos, y llama por
  orden al Wi-Fi, a `usb_enet` (si se apuntó) y al original. Quien no tiene el turno deja pasar.
- Para USB Ethernet el cambio es mínimo: pide el gancho al árbitro, pide turno antes de activarse, lo
  devuelve al apagarse y suelta a sus clientes si el árbitro se lo pide. Sin `usb_enet` en el proyecto, el
  puente funciona igual.

**Turno (`net_prefer`).** "Cable" es USB Ethernet o una conexión propia de la consola (su puerto o su
inalámbrico oficial). Con `enet` (por defecto), el Wi-Fi solo entra si no hay cable; con `wifi`, entra
siempre que esté asociado. Un cambio tiene que mantenerse 3 s (`NET_PREFER_HOLD_MS`) para que un corte
breve no mueva la red. El que sale avisa de enlace caído y suelta a sus clientes antes de que entre el
otro; el turno se pasa con una operación atómica, así que nunca están los dos.

**Interfaz.** Usa el bit 0x08, el mismo que USB Ethernet, y dice "100 Mbps dúplex completo, negociado" sin el bit
inalámbrico: ese bit pertenece al adaptador oficial. Los registros del PHY los contesta el original.

**Direcciones.** XNet pone en sus tramas la MAC de la consola, y un punto de acceso solo acepta la de la
estación asociada. El puente cambia la de origen por la del adaptador al enviar (y la del emisor en ARP) y
hace lo contrario al recibir. En las peticiones DHCP activa el bit de difusión (RFC 2131), porque una
respuesta dirigida a la MAC de la consola no llegaría por el aire. Si el driver usa la MAC de la consola,
no cambia nada. La red ve la MAC del adaptador, y el servidor DHCP, la de la consola dentro del mensaje.

**Límites.** MTU 1500: 1514 bytes por trama; lo que pase se descarta. Colas llenas: se descarta la trama
nueva y se cuenta. NicXmit solo copia, encola y avisa. Con el enlace caído se vacían las colas de datos,
nunca la de avisos. Lista de avisos llena: ese aviso sale en el acto, como último recurso.

**Clientes.** Solo los de filtro 0x1A; los del depurador siguen con el puerto interno. NicDetach espera a que
nadie use al cliente antes de pasar al original. Mientras alguien entra o sale no se recorre la lista.

**Fallos.** Si otro plugin pisa un gancho, o salta una excepción, el puente se apaga hasta reiniciar y la
consola sigue con su red.

## Qué falta por saber en consola

- Si XNet renueva la IP con el corte de 300 ms que se le presenta al entrar el Wi-Fi.
- Si los grupos multicast de juegos llegan todos (se miran la tabla del kernel y los que pasan por 517).
- Rendimiento con 64 tramas por cola.

## Comprobación de licencia

Hecha al cerrar W4, con el código ya escrito: un script comparó los doce archivos nuevos con los 56 de
`src/usb_enet*` por líneas iguales, secuencias de 12 tokens, forma del código (40 tokens con los nombres
borrados) y comentarios (6 palabras seguidas).

- Sin comentarios comunes y sin ningún tramo con la misma forma.
- Lo que coincide es del lenguaje, del SDK o de AnyLink: `#include` propios, `__except (EXCEPTION_EXECUTE_HANDLER)`,
  bucles `for`, ceros, `ResolveModuleExport("xboxkrnl.exe", ...)` y el relleno de `nop` de los trampolines,
  que usan también otros ganchos del proyecto.
- Salió un caso: las cinco líneas que crean el hilo en `wifi_thread.cpp` eran las habituales del proyecto,
  también presentes en `usb_enet_bridge.cpp`. Se reescribieron.
- Límite: una herramienta compara texto y forma, no decide sobre derechos de autor.
