# Arquitectura Wi-Fi USB (`src/wifi/`)

Plan de módulos. Solo existe lo marcado "hecho"; el resto son responsabilidades previstas, sin
código, y las fases siguientes pueden ajustarlas.

```
USB ─> wifi_device_db ─> usb_modeswitch ─> usb_combo_owner ─> drivers (aic8800 | rtw88 | mt76)
                                                                     │ wifi_hal
                       wifi_selector ─> wifi_core + wifi_supplicant ─┤
                                                                     └─> net_bridge ─> red de la consola
```

| Módulo | Responsabilidad | Estado |
|---|---|---|
| `wifi_device_db` | Tabla VID:PID: familia, chip, modo almacenamiento e identidad tras el cambio, Bluetooth esperado y drivers candidatos. Cabecera pura | hecho (W0) |
| `usb_modeswitch` | Sacar del modo almacenamiento a los adaptadores que arrancan así. Solo entradas `WIFI_F_STORAGE`; un `WIFI_F_AMBIGUOUS_ID` necesita otra confirmación antes de enviarle nada | hecho (W1), sin verificar en consola |
| `usb_combo_owner` | Dice de quién es cada interfaz (E0 a la pila BT, FF al Wi-Fi) y vuelca descriptores al log | hecho (W1); la entrega al Wi-Fi, con el AIC8800D80 (W5) |
| `usb_bandwidth_policy` | Cuánto puede encolar el Wi-Fi: HID y HCI pasan antes. Cabecera pura | hecha (W1), en uso en el driver AIC (W5); porcentajes sin ajustar en consola |
| `wifi_hal` | Interfaz común de drivers softMAC (rtw88, mt76: el 802.11 lo pone `wifi_core`) y fullMAC (aic8800: lo pone su firmware) | hecha (W3); la implementan `aic8800/` (W5), `rtw88/` (W6) y `mt76/` (W7). Un softMAC cuyo firmware recorre los canales lo dice con `WIFI_CAP_HW_SCAN` |
| `wifi_usb_port`, `wifi_usb_share` | Transporte USB de los softMAC: acople, endpoints, transferencias, hilo de servicio, reintentos y desconexión. Cada familia aporta un `WifiUsbClient` | hecho (W6), sin verificar en consola |
| `wifi_core`, `wifi_frame` | 802.11: escaneo, tabla de redes, autenticación, asociación y tramas de datos; dirige también a los fullMAC | hecho (W3); lo arranca el driver AIC (W5), sin verificar en consola |
| `wifi_regdom`, `wifi_regdb` | Canales y potencia por país (wireless-regdb, ISC) | hecho (W3) |
| `wifi_crypto` | SHA-1, HMAC, PRF, PBKDF2, AES, key wrap y CCMP propios | hecho (W3), probado en host con vectores publicados |
| `wifi_supplicant` | WPA2 personal, código propio con hostap (BSD-3-Clause) como referencia. También las claves de WPA3 y de PMF | hecho (W3 y W8), probado solo en host |
| `wifi_sae`, `wifi_p256` | WPA3 personal: SAE con hash-to-element, grupo 19, sobre micro-ecc de `src/ampjack` | hecho (W8), probado solo en host |
| `net_bridge`, `net_bridge_core` | Presenta el enlace como red de la consola. No copia `src/usb_enet` (GPL-2.0-only): [NET_BRIDGE.md](NET_BRIDGE.md) | hecho (W4), sin verificar en consola |
| `../nic_arbiter`, `net_prefer` | Dueño único de los puntos de red del kernel, y quién tiene la red: cable o Wi-Fi | hecho (W4), sin verificar en consola |
| `wifi_thread` | El hilo del Wi-Fi: une el driver, `wifi_core` y `net_bridge` | hecho (W4), sin verificar en consola |
| `wifi_link`, `wifi_ini` | Conexión automática a las redes de `wifi.ini`, reintentos, estado para el Manager y formato del archivo | hecho (W5, W8), sin verificar en consola |
| `wifi_sys_thread` | Crea los hilos de sistema del Wi-Fi | hecho (W5) |
| `net_loopback` | Red simulada para probar el puente sin adaptador. Solo diagnóstico | hecho (W4), sin verificar en consola |
| `wifi_selector` | Qué driver usa cada adaptador: orden, descarte, recuerdo y elección manual. Lógica pura | hecho (W8), sin verificar en consola |
| `wifi_store` | Dueño único de `wifi.ini` y de lo que ve y pide el Manager por IPC | hecho (W8), sin verificar en consola |
| `aic8800/` | Carga de firmware y driver fullMAC. Licencia sin aclarar; solo con `ANYLINK_WIFI_AIC=1` | carga y Bluetooth (W2, [AIC8800_BT.md](AIC8800_BT.md)) y Wi-Fi (W5, [AIC8800_WIFI.md](AIC8800_WIFI.md)), sin verificar en consola |
| `rtw88/` | Driver softMAC Realtek (port BSD-3-Clause): [RTW88.md](RTW88.md) | hecho (W6), sin verificar en consola |
| `mt76/` | Driver softMAC MediaTek: MT7921AU y MT7612U (port BSD-3-Clause-Clear): [MT76.md](MT76.md) | hecho (W7), sin verificar en consola |

## Ajuste e IPC

- `config.ini`: `wifi=0` (por defecto) o `wifi=1`. Con `1` se comparten los puntos de red del kernel y, si
  hay driver o red simulada, arranca el hilo del Wi-Fi. Modo seguro y `cloud_gaming_mode=1` lo dejan apagado.
- `config.ini`: `net_prefer=enet` (por defecto) o `wifi`: quién gana con cable y Wi-Fi a la vez.
- `config.ini`: `diag_net_loopback=0` (por defecto) o `1`: con `wifi=1`, una red simulada en lugar del
  Wi-Fi. **La consola se queda sin red real.** `wifi=1` nunca la activa por sí solo.
- Las tres se leen al arrancar: un cambio necesita reiniciar.
- `config.ini`: `wifi_country=auto` (por defecto) o dos letras ISO (`wifi_country=MX`). `auto` usa la región
  de la consola. Sin región conocida, o con un país que no está en la tabla: dominio mundial, el más
  restrictivo. Con `wifi=1` el resultado sale en el log (`[WIFI] Pais`).
- `config.ini`: `usb_modeswitch`, no depende de `wifi`. `0` apagado; `1` (por defecto) adaptadores
  inequívocos de la tabla; `2` además 1111:1111 si su producto empieza por `88M80`. Otro valor: apagado.
  El modo seguro lo apaga. Con `0` tampoco se carga el firmware del AIC8800D80.
- `wifi.ini`, junto a `config.ini`: redes y claves ([formato](AIC8800_WIFI.md)). Va aparte para que la clave
  no pase por `config.ini`, que se comparte. Solo lo escribe el plugin (`wifi_store`), desde el bucle principal.
- IPC ordinal 87 `AnyLink360_WifiGet(opcion)`: solo lectura, devuelve `0x100 | valor`.
  `ANYLINK_WIFI_GET_ENABLED` es el ajuste `wifi`; `ANYLINK_WIFI_GET_STATE`, el estado (`wifi_ui_state.h`)
  que el Manager enseña en Bluetooth.
- IPC 88 `AnyLink360_WifiInfo` (estado, adaptador y enlace), 89 `AnyLink360_WifiList` (redes vistas y guardadas,
  sin claves) y 90 `AnyLink360_WifiDo` (encender, buscar, guardar, olvidar, conectar, driver, país). Estructuras en
  `anylink_ipc.h`. El Manager los busca por separado: con un plugin sin ellos, lo dice y no enseña opciones.

## Núcleo 802.11 y WPA2 (W3)

Reglas para los drivers (hilo, buffers, ancho de banda, log): `wifi_hal.h`. `WifiCore_Tick` va en el hilo del
Wi-Fi, cada 10 ms (sección siguiente). La PMK se calcula ahí, a trozos de 256 iteraciones, nunca en el hilo
de mandos o Bluetooth. `WifiCore` ocupa unos 55 KB.

- **Redes admitidas:** abiertas, WPA2-PSK y WPA3-Personal con CCMP de pareja y de grupo. Las demás se ven en la
  lista con su motivo: WEP, WPA1, grupo TKIP, empresa, WPA3 sin hash-to-element o un adaptador sin WPA3.
- **Escaneo:** activo (45 ms por canal) o pasivo (120 ms) en DFS y donde el país no deja iniciar
  transmisiones. En un canal pasivo solo se pregunta por una red oculta tras oír un beacon en él.
- **Anchos:** 20 MHz en 2.4 GHz, para dejar sitio al Bluetooth; hasta 80 MHz en 5 GHz. Sin 6 GHz.
- **Claves:** una clave ya instalada no se vuelve a instalar (KRACK); un M3 o un mensaje de grupo repetido
  se contesta sin tocar contadores. El PN de cada trama tiene que crecer, por TID. Con claves puestas
  solo se acepta en claro el saludo dirigido a nosotros.
- **PMKID:** si el del M1 no cuadra solo se anota: el punto de acceso de la captura real de las pruebas lo
  manda mal con la clave buena.
- **Block Ack al recibir** (solo si el driver da `rxBa`; hoy, rtw88): dos TID a la vez, 32 tramas y sin A-MSDU dentro. Una
  trama perdida detiene a las siguientes 50 ms como mucho, o hasta el BAR. Con clave nueva se tira lo guardado.
- **Lo que no hace:** fragmentos (se descartan), agregación al enviar, asociación HE en
  softMAC, seguir un cambio de canal (CSA), escanear conectado, roaming, prioridades WMM al enviar
  (todo va en TID 0).

## WPA3 y PMF (W8)

- **SAE:** grupo 19 y solo hash-to-element (H2E). Un punto de acceso solo WPA3 sin H2E no conecta y se explica; uno
  mixto sin H2E usa WPA2 en automático. Se valida todo lo que llega: elemento en la curva, escalar en rango,
  reflexión, grupo rechazado, anti-clogging token (con límite) y confirm en tiempo constante.
- **Nunca se baja en silencio:** con `security=wpa3` no hay WPA2. En automático, tras dos fallos de SAE que no son de
  la clave en una red mixta, WPA2 hasta reiniciar y una línea en el log.
- **PMF:** obligatorio con SAE; con WPA2, solo si el punto de acceso lo exige. BIP-CMAC-128, SA Query, y
  deauth/disassoc protegidos en los dos sentidos.
- **Drivers:** rtw88, mt76x2 (tramas de gestión cifradas por software) y mt7921 (las cifra el chip). AIC8800, no.
- **Coste:** seis pasos y cuatro multiplicaciones de punto, una por vuelta del hilo como mucho; 2,74 ms cada una en el
  PC de pruebas, sin medir en consola. La inversión final de micro-ecc no es de tiempo constante.

## Selector de driver (W8)

- Orden: el elegido a mano (solo ese); si no, el recordado por VID:PID; luego la tabla. Solo hay dos candidatos en los
  0E8D desconocidos (mt7921 y mt76x2): se lee el identificador del chip antes de escribir nada.
- Se cambia si el driver no arranca, tras tres búsquedas sin redes o cuatro conexiones fallidas que no son por la clave
  (en estos dos casos, solo si queda otro). El descartado no se repite hasta reiniciar la consola, ni al reconectar.
- Si falla el recordado se borra su entrada y se sigue en automático. No se reinicia el Bluetooth del combo.
- Un A69C desconocido se identifica, pero no se prueba: el driver AIC solo atiende al AIC8800D80.

## Hilo del Wi-Fi (W4)

`wifi_thread.cpp`, un hilo de sistema en la CPU 3, en PASSIVE_LEVEL. Se crea con `wifi=1`, cuando hay una
fuente de red y ha terminado la protección de arranque del Bluetooth. Con enlace tiene
prioridad 20, porque con menos el juego o el menú (13 a 17) solo le dejaban la CPU una vez por fotograma. La
consola recorta a 9 los hilos de sistema aunque se pida TIME_CRITICAL: hay que subir antes el tope del KTHREAD;
sin enlace vuelve a la normal, porque al conectar calcula la clave. Cada vuelta, a los 10 ms o antes si algo lo
despierta (2 ms si el reparto del USB rechazó una transferencia):

1. `source->tick`: el driver recoge lo que dejaron sus callbacks USB y llama a `WifiCore_Tick`.
2. `NetBridge_PopTx` y `source->send`, hasta 32 tramas: lo que la consola quiere enviar.
3. `NetBridge_Service`: decide si toca Wi-Fi, adopta clientes y avisa del enlace.

**Por qué 20 y no 18.** En las CPU 2 a 5 el kernel reparte cada fotograma con dos máscaras de prioridades
(`xw_plugin.c`, «the system window»): 1 ms tras el refresco corren 0-9, 18, 20, 21, 23...; el resto, 0, 1, 10-17, 19,
20, 22, 23... La 18 solo está en la primera, así que el hilo paraba unos 15,6 ms por fotograma y la red
no pasaba de 8 Mbit/s. La 20 está en las dos: en consola, lo que espera una recepción bajó de 9,2 ms a 0,009 y una subida
por FTP pasó de 8 a unos 21 Mbit/s. En la CPU 1 no hay ventana y con 18 el hilo no volvió a correr. Con 20 pasa por
delante del juego en la CPU 3: el hilo no debe esperar nunca dando vueltas.

| Quién llama | A qué | En qué hilo |
|---|---|---|
| Driver, al tener el chip listo | `WifiThread_Attach(source)`, con la MAC ya leída | cualquiera, PASSIVE |
| Driver, al quitar el adaptador | `WifiThread_Detach(source)`: vuelve cuando el hilo ya no la usa | cualquiera **menos** el del Wi-Fi, PASSIVE |
| Callback USB del driver | `WifiThread_Wake` y nada más de esta capa | DISPATCH |
| `WifiCore` (`rx_eth`, `state`) | `NetBridge_Receive`, `NetBridge_SetLink` | hilo del Wi-Fi |
| XNet (NicXmit) | copia a la cola y despierta al hilo | el del juego, hasta DISPATCH |
| DPC de `net_bridge` | entrega tramas y avisos de envío a XNet | CPU 2, DISPATCH |
| Bucle principal | `WifiThread_TickPassive`, `NicArbiter_ReportUsbCable` | principal |

Un softMAC nuevo solo añade su `WifiUsbClient` a `kClients` en `wifi_usb_port.cpp`. Un driver con transporte propio rellena un `WifiNetSource` y el `WifiCoreHost` (`ctx`, `random`, `log`); luego
`WifiThread_FillCoreHost` pone `state` y `rx_eth`. En `send` llama a `WifiCore_SendEthernet`; en `tick`, a
`WifiCore_Tick`. `WifiCore` solo se toca desde este hilo. Una sola fuente a la vez.

Orden de arranque: `WifiThread_Configure` va antes que `UsbEnet_Initialize`, porque decide si los puntos de
red se comparten. Al cerrar: `WifiThread_Shutdown`, `UsbEnet_Shutdown`, `NicArbiter_Shutdown`.

## Tabla de adaptadores

- `Wifi_Match(vid, pid, claseDeInterfaz)`: un VID:PID conocido solo coincide con su clase (FF Wi-Fi,
  08 almacenamiento), así que la interfaz Bluetooth de un combo nunca sale como Wi-Fi.
- Desconocidos: interfaz FF con VID 0BDA (rtw88), 0E8D (mt7921 y luego mt76x2) o A69C (aic8800). El
  driver debe confirmar el chip leyendo sus registros antes de usarlo.
- Fuera a propósito: 045E:02E6 y 045E:02FE (Xbox Wireless Adapter, lo maneja AmpJack). No están los
  IDs de rtw8723du, rtw8814au, mt7925, mt7663u ni mt76x0.
- De 5723, 5724 y 368B:8D81 no se conoce la identidad posterior. 368B:8D81 es además la identidad
  del AIC8800D80 ya en marcha en algunas marcas; la tabla solo recoge su cara de almacenamiento.

## Cambio de modo (`usb_modeswitch`)

Hechos, de fuentes públicas (leídas en W1; no se copia su código):

- **A69C:5721 cambia con una expulsión normal** y pasa a A69C:8D80. Lo documenta la
  [guía de Olimex](https://www.olimex.com/Products/USB-Modules/WiFi/USB-WIFI6-5G/resources/AICSemi-a69c-8d81-Olimage-guide.pdf)
  y lo hace también la regla udev de [shenmintao/aic8800d80](https://github.com/shenmintao/aic8800d80),
  que aplica `eject` a 5721, 5723 y 5724 (y a otros PID que no están en la tabla).
- **1111:1111 no atiende la expulsión.** Necesita un CDB de 16 bytes, `FD 00 .. 00 F2`, sin fase de
  datos, publicado por [olamellberg/AIC8800D80](https://github.com/olamellberg/AIC8800D80) (MIT). El ID
  es genérico; el adaptador se reconoce por su producto, `88M80`.
- Aclaración sobre W0: la [guía de wilodxd](https://github.com/wilodxd/aic8800d81-linux-bluetooth) que
  habla de un comando de fabricante se refiere a 1111:1111, no a 5721.
- **A69C:8D80 es la ROM de arranque: no tiene Bluetooth.** Tras cargarle el firmware vuelve como
  A69C:8D81 con tres interfaces (0 HCI, 1 SCO, 2 Wi-Fi) o, sin la parte Bluetooth, como A69C:8D83 con
  una sola. Bluetooth y Wi-Fi son, por tanto, el mismo dispositivo USB, y el Bluetooth no aparece solo
  con el cambio de modo: hay que cargar el firmware (W2, [AIC8800_BT.md](AIC8800_BT.md)).

Qué hace AnyLink:

1. En `MatchDevice` reclama solo una interfaz 08/{02,05,06}/50 de un VID:PID con `WIFI_F_STORAGE`
   (`Msw_Decide`). Cualquier otra unidad USB la sigue rechazando y la monta la consola.
2. START STOP UNIT (expulsar). Si no contesta, lo rechaza o no se va en 3 s: PREVENT ALLOW MEDIUM
   REMOVAL (permitir) y START STOP UNIT otra vez. Tres envíos como mucho, 3 s de espera y 20 s de tope.
   Tras un fallo de transporte: Bulk-Only Reset, CLEAR_FEATURE(HALT) y reapertura de los pipes.
3. Tres intentos por VID:PID y arranque. Agotados, lo monta la consola como disco.
4. 1111:1111 con `usb_modeswitch=2`: se reclama, se lee el producto y, si no es `88M80`, no se le
   envía nada; un reset USB lo devuelve a la consola y no se vuelve a reclamar. El CDB `FD..F2` no se
   envía a ningún otro VID:PID.
5. Ya enchufado al cargar el plugin: `UsbdGetDeviceDescriptor` guarda un solo descriptor por
   controlador: el del último que enumeró. Las direcciones USB se dan en orden, así que es el de la
   dirección más alta, esté en la raíz o detrás de un hub (`Msw_LastDevice`). Se reenumera solo si además
   lo tiene el driver de almacenamiento del kernel (palabra +08h de su objeto: `00020800`; la de un hub es
   `00010900`) y tiene una interfaz; si no, el log pide desenchufarlo y volver a enchufarlo. Si en el mismo
   controlador se enumera después otro aparato, el adaptador no se reconoce y hay que reconectarlo.
   Riesgo que queda: si el adaptador se quitó justo antes y en ese controlador hay solo una memoria,
   esa memoria se reenumera una vez (nunca recibe el comando: al volver, su VID:PID real no coincide).

Solo con el kernel 17559, donde las llamadas USBD van serializadas.

**Realtek, 0BDA:1A2B (W6).** Es la cara de CD de varios chips; vuelve con otro PID y entonces se sabe cuál es.
Cambia con la expulsión normal, desde X12b también con `wifi=0`: detrás puede haber Bluetooth. 0BDA:A192 queda fuera: es un RTL8192FU, sin driver aquí. Fuentes en [RTW88.md](RTW88.md).

**MediaTek, 0E8D:2870 (W7).** Cara de CD de algunos MT7612U; vuelve como 0E8D:7612, sin Bluetooth. Lleva
`WIFI_F_WIFI_ONLY`: solo se toca con `wifi=1`; con `wifi=0` la monta la consola, como antes.
Fuentes en [MT76.md](MT76.md).

## Combos (`usb_combo_owner`)

- La interfaz HCI la elige `HciUsb_ParseConfigDescriptor`, la misma función del driver Bluetooth, y
  `UsbdMatchDeviceCb` no cambia para ellas: el módulo clasifica y escribe, no decide el acople.
- La interfaz Wi-Fi la reclama el driver AIC o `wifi_usb_port`, solo con `wifi=1`. Con `wifi=0`, o sin driver para ese chip,
  queda identificada y sin reclamar.
- HCI en interfaz FF (AICSemi): se deduce por los endpoints (interrupción + bulk) si hay otra FF con
  bulk. Ninguna fuente pública consultada lo muestra; se anota y nadie la abre.
- 368B:8D81: con `ANYLINK_WIFI_AIC=1`, sus interfaces E0/01/01 y FF pasan (`UsbCombo_IsRunningAic`); la
  de almacenamiento se sigue rechazando (issue #38). Sin esa opción, todo él cuenta como almacenamiento.
- Volcado `[WIFI-USB]`: una vez por VID:PID y arranque, solo IDs relacionados con Wi-Fi, con el
  descriptor completo en hexadecimal (sirve para hacer pruebas host con hardware real).

## Ancho de banda (`usb_bandwidth_policy`)

HID y HCI no preguntan. El Wi-Fi pide permiso antes de cada bulk: con HID o HCI esperando, no pasa
(salvo una trama cada 20 ms, para no quedarse parado); si no, hasta el 70 % del bus en ventanas de
4 ms, o el 40 % con audio Bluetooth, menos 64 bytes por ms y mando. Los porcentajes son de partida:
hay que ajustarlos en consola. La carga la da `UsbBt_GetBandwidthLoad`; la usa el driver AIC al enviar y al
pedir más datos.
