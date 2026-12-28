# Fase 2: mejoras BLE (diseño desde la especificación Bluetooth)

Base: código v6.0 tras la fase 1 (commit ca5d70a). Las ideas vienen del fork
HG-ERIK/Bluetooth-Only-AnyLink (commits 02668d4, d12aa02, 0182034), que no tiene licencia:
**no se copia su código**. Todo lo de abajo sale de la Bluetooth Core Specification
(Vol 3 Part A §4.20-4.21 L2CAP LE signaling, Vol 3 Part F ATT, Vol 4 Part E §7.8 comandos y
eventos LE). Acreditar la idea en README y docs: "Idea de mantener los enlaces BLE: fork de
HG-ERIK; reimplementado desde la especificación".

Puntos de anclaje en el código actual:
- src/ble_hogp.cpp: BleHogp_OnAclPacket despacha por CID (hoy solo 0x0004 ATT y 0x0006 SMP);
  BleHogp_OnHciEvent trata el evento LE Meta 0x3E (subeventos 0x01, 0x03, 0x04, 0x0A);
  BleHogp_Tick(elapsedMs); g_sendL2cap, g_sendCmd, g_sendWait; g_haveLtk/g_ltk/g_ltkRand/g_ltkEdiv.
- src/ble_gatt.cpp: BleGattClient::OnPdu (switch por opcode ATT).
- src/usb_bt_driver.cpp ~6027: bloque leSupported (LE_Read_Buffer_Size 0x2002).
- src/main.cpp 2636 y 2671: AnyLink360_ForgetSavedDevice / AnyLink360_ForgetDeviceByMac.

Toda la lógica pura va en un header nuevo `src/ble_link_policy.h` (sin dependencias de
plataforma) para poder probarla en host. ble_hogp.cpp solo llama a esas funciones y envía.

## 1. Petición de parámetros de conexión por L2CAP (CID 0x0005)
El mando (periférico) puede pedir otros parámetros con Connection Parameter Update Request.
Si nadie responde, el mando corta el enlace. Hoy el CID 0x0005 se descarta.

Formato del paquete de señalización: code(1) identifier(1) length(2 LE) data.
- Request code 0x12, length 8: IntervalMin(2) IntervalMax(2) Latency(2) Timeout(2).
  Unidades: intervalo 1,25 ms; timeout 10 ms.
- Validación (función `BleLink_ConnParamsValid(min,max,lat,timeout)`):
  6 <= min <= max <= 3200; lat <= 499; 10 <= timeout <= 3200;
  y timeout_ms > (1 + lat) * max_ms * 2, que en unidades es `timeout * 4 > (1 + lat) * max`
  (usar u32 para no desbordar).
- Respuesta code 0x13, mismo identifier, length 2, result(2): 0x0000 aceptado, 0x0001 rechazado.
- Si se acepta, enviar HCI LE Connection Update (opcode 0x2013), 14 bytes:
  handle(2) min(2) max(2) latency(2) timeout(2) minCE(2)=0 maxCE(2)=0.
- Cualquier otro code par desconocido (petición) en el CID 0x0005: Command Reject code 0x01,
  mismo identifier, length 2, reason 0x0000 (command not understood). No responder a
  respuestas (0x13, 0x01, 0x15...) ni a códigos impares.
- Log: una línea por petición con los 4 valores y aceptado/rechazado, sin spam (máximo 4
  por conexión).

## 2. Evento LE Remote Connection Parameter Request (subevento 0x06, BT 4.1+)
En adaptadores 4.1+ la misma petición puede llegar por el enlace LL como subevento 0x06.
- Tras confirmar leSupported en usb_bt_driver, enviar HCI LE Set Event Mask (0x2001) con
  8 bytes `3F 00 00 00 00 00 00 00`: la máscara por defecto (bits 0-4) más el bit 5
  (subevento 0x06). No activar el bit 9 (Enhanced Connection Complete): si se activa, el
  controlador deja de enviar el 0x01 normal. Si el comando falla, registrar y seguir: no es
  fatal.
- Subevento 0x06: handle(2) min(2) max(2) latency(2) timeout(2). Si
  BleLink_ConnParamsValid: LE Remote Connection Parameter Request Reply (0x2020), 14 bytes
  handle min max latency timeout minCE=0 maxCE=0. Si no: Negative Reply (0x2021),
  handle(2) reason 0x3B (unacceptable connection parameters).
- El Command Complete de 0x2013/0x2020/0x2021 y el subevento 0x03 (Connection Update
  Complete) ya existentes solo se registran.

## 3. ATT: no dejar peticiones del mando sin respuesta
AnyLink es cliente GATT y no expone atributos, pero el mando puede mandar peticiones
(el canal ATT es bidireccional). Sin respuesta, el mando corta a los 30 s (timeout de
transacción ATT). En BleGattClient::OnPdu:
- Handle Value Indication (0x1D): procesarla como la notificación y responder siempre
  Handle Value Confirmation (1 byte: 0x1E).
- Exchange MTU Request (0x02): responder Exchange MTU Response (0x03) con nuestro Rx MTU
  (2 bytes LE). Valor: `BleLink_ChooseMtu(rxBufCap)` = min(247, rxBufCap - 4), nunca menos
  de 23 (rxBufCap = tamaño de g_rxBuf, el buffer de reensamblado L2CAP). No cambiar el MTU
  que ya negocia nuestro propio Exchange MTU.
- Otras peticiones (opcode sin bit 0x40 de comando y que no es respuesta ni notificación):
  Error Response 5 bytes `01 <opcode> <handle LE (2)> <error>`. error = 0x0A (Attribute Not
  Found) para Find Information 0x04, Find By Type Value 0x06, Read By Type 0x08 y Read By
  Group Type 0x10 (handle = el de inicio del rango); 0x01 (Invalid Handle) para el resto
  (Read 0x0A, Read Blob 0x0C, Read Multiple 0x0E, Write 0x12, Prepare 0x16, Execute 0x18).
  Nunca responder a comandos (bit 0x40, p. ej. Write Command 0x52) ni a notificaciones.
- Función pura: `BleLink_BuildAttErrorFor(const u8* pdu, u16 len, u8 out[5])` devuelve
  false si no hay que responder.

## 4. Guardar el emparejamiento BLE
Hoy la LTK vive solo en RAM y cada reinicio obliga a re-emparejar.
- Archivo propio: `<carpeta de config>\ble_bonds.bin` (la misma que usa SaveAnyLinkConfig).
  Formato: magic 'ALBB'(4) version(1)=1 count(1) reservado(2), luego hasta 16 entradas de
  40 bytes: addr(6) addrType(1) keySize(1) ltk(16) ediv(2) rand(8) flags(1) reservado(5);
  al final CRC-32 de todo lo anterior. Escritura atómica: escribir `.tmp` y renombrar, como
  la config. Lectura: si magic, versión, tamaño o CRC no cuadran, ignorar el archivo entero.
- Serializar/parsear en `ble_link_policy.h` (`BleBonds_Serialize`, `BleBonds_Parse`,
  `BleBonds_Upsert`, `BleBonds_Remove`). Al llenarse, reemplazar la entrada más antigua
  (guardar un contador de uso en flags/reservado).
- Al terminar la distribución de claves con LTK recibida: Upsert y guardar desde el worker
  (no desde el callback HCI). Al conectar a una dirección con bond: cargar LTK/EDIV/Rand y
  cifrar con ella (ruta g_haveLtk existente).
- Borrar: en Encryption Change con fallo (ruta actual que pone g_haveLtk=false) quitar la
  entrada de esa dirección; ForgetSavedDevice borra todas; ForgetDeviceByMac borra la suya.
- La LTK es un secreto: nunca en logs, HANDOFF ni informes. Logs solo con la dirección.

## 5. Mantenimiento del enlace
Constantes en `ble_link_policy.h`, función pura `BleLink_TickDecision(state, msSinceRx,
msSinceConnect, gattReady, requestOutstanding)` que devuelve NADA / KEEPALIVE / DISCONNECT.
- Watchdog de arranque: conectado (handle != 0) pero GATT no listo a los 20 s → HCI
  Disconnect con reason 0x13 y log. (El timeout de 15 s de BLE_CONNECTING ya existe.)
- Keep-alive: con GATT listo, si no hubo tráfico ATT recibido en 10 s y no hay una petición
  ATT propia pendiente, enviar un Read Request a un handle legible ya conocido (Report Map o
  Battery Level). Si no se conoce ninguno, no enviar nada. Según el fork, sin esto algunos
  mandos se desconectaban con reason 0x22 tras ~40 s quietos: **dato del autor del fork, sin
  comprobar**, por eso va detrás de un ajuste `ble_keepalive=1` (por defecto 1) en config.ini.
- g_idleMs actual: sustituirlo por "ms desde el último ATT recibido".

## 6. Opcional (Opus): worker de usb_bt_driver por evento
Solo si sobra cuota. Cambiar el Sleep de sondeo por esperar a un evento con timeout que el
callback de datos señaliza, y usar tiempo real transcurrido en los Tick. Medir antes y
después: latencia de entrada (marca en el log) y CPU. Si algo empeora, no se deja.

## No integrar
- Leer reportes BLE dentro de la interrupción USB (el autor del fork no lo probó con mando;
  corre sin locks en contexto de interrupción).
- Quitar Steam Controller, dongle.ini, test tone, self test, firmwares no Realtek o la lista
  de adaptadores de red; otra dirección de carga; el Manager de una pantalla; textos solo
  en inglés.

## Pruebas host: tests/host/test_ble_link_maint.cpp
- ConnParamsValid: casos límite (6/3200, lat 499, timeout 10/3200, la desigualdad justo en el
  borde) y rechazos.
- Builder de respuesta L2CAP 0x13 y Command Reject; no responde a 0x13/0x01.
- Builder de LE Connection Update y Remote Param Reply/Negative Reply (bytes exactos).
- ATT: Confirmation a Indication, MTU Response, Error 0x0A/0x01 por opcode, nada para 0x52,
  0x1B ni respuestas.
- Bonds: serializar→parsear, CRC malo, versión mala, 17 entradas (reemplaza la más antigua),
  Remove, archivo truncado.
- TickDecision: watchdog a 20 s, keep-alive a 10 s, sin keep-alive con petición pendiente o
  sin handle conocido, nada con ble_keepalive=0.
Añadir la prueba a tests\host\run_host_tests_msvc.cmd.

## Pruebas en consola (para PRUEBAS_Y_LOGS.md, sección Fase 2)
1. Mando Xbox BLE (Series X|S): conectar, dejarlo quieto 3 minutos, comprobar que sigue
   conectado; log con "[BLE] Connection timing ... accepted" o el subevento 0x06.
2. Reiniciar la consola: el mismo mando reconecta sin re-emparejar.
3. FORGET BT: borra el bond; el siguiente intento empareja de cero.
4. Con ble_keepalive=0 repetir el paso 1 y anotar si corta y con qué reason.
