# Auditoría Completa de GitHub y Reddit — AnyLink 360 v5.0.0 (2026-12-20)

Auditoría realizada en modo **solo lectura** sobre los **53 issues** del repositorio `https://github.com/Tupapa2712/AnyLink360/issues` (**21 abiertos**, **32 cerrados**) y reportes comunitarios de Reddit (`r/360hacks`, `r/xbox360`, `r/XboxModding`), contrastados directamente contra el código actual de `Versión 5.0` (build `20261220-2002+a95e5c3c`).

> **Regla de honestidad técnica:** Ningún issue dependiente de hardware se marca como "verificado en consola" sin un log real del build final. Todos los estados distinguen explícitamente entre **corregido en código (pendiente de prueba de hardware)**, **instrumentado (pendiente de log/hardware)**, **no soportado / límite de hardware**, **verificado en consola por el usuario**, **duplicado** o **no reproducible**.

---

## 1. Resumen Ejecutivo

| Categoría | Cantidad | Issues |
|---|---:|---|
| **Abiertos — Corregidos en código (pendiente prueba hardware v5.0)** | 11 | `#24` (hotplug OK, cold-boot pendiente), `#33`, `#36`, `#37` (BLE), `#42`, `#43`, `#44`, `#45`, `#46`, `#48`, `#49`, `#52` *(nota: `#24` ya confirmado funcional por el autor con replug; cold-boot allowlist en v5.0)* |
| **Abiertos — Instrumentados / diagnóstico seguro (pendiente log `diag_verbose=1`)** | 6 | `#32`, `#34`, `#35`, `#47`, `#50`, `#51` |
| **Abiertos — Límite de hardware / fuera de alcance seguro** | 3 | `#38` (AICSemi storage; Vader 4 Pro sí mejorado en v5.0), `#40` (Direwolf 4 en modo XInput `045E:028E`), `#53` (ShanWan Twin falla en kernel USBD antes de `MatchDevice`) |
| **Cerrados — Resueltos / confirmados / históricos (v1.x–v4.1)** | 32 | `#1`–`#23`, `#25`–`#31`, `#39`, `#41` |
| **Total GitHub auditado** | **53** | `#1` a `#53` |

---

## 2. Fichas Detalladas — Issues Abiertos en GitHub (21)

### #24 — iPega PG-9218 / ShanWan 2.4 GHz (`2563:0404`)
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/24 · `OPEN` (el usuario escribió *"Closing this issue now"* el 2026-12-14 pero quedó abierto)
- **Síntoma:** Dongle 2.4 GHz `2563:0404` no entregaba input en v2.0; ZIP del Manager tenía rutas `\`.
- **Evidencia disponible:** Comentario del usuario (`guitonho642`, 2026-12-14): funciona perfecto tras clean install v3.0 reconectando el dongle una vez tras arrancar.
- **Archivo / función afectada:** `src/usb_filter.cpp` (`UsbFilter_Is24GHzDongle`, `UsbFilter_IsColdBoot24GHzAllowlisted`), `src/usb_bt_driver.cpp` (`ProbeAndResetColdBoot24GHzDonglesOnce`), `package_release.ps1` (ZIP con `/`).
- **Causa raíz:** Faltaba reclamo explícito de `2563:0404` y re-enumeración selectiva en arranque en frío.
- **Cambio realizado:** Ya en v5.0: reclamo 2.4 GHz + allowlist de arranque en frío con doble guarda anti-reset si ya está activo.
- **Tests:** `test_v5_fixes` (`TestColdBootAllowlistAndAicSemi` — `2563:0404` permitido).
- **Estado:** **Corregido en código / confirmado en hotplug; arranque en frío pendiente de prueba de hardware en v5.0.**

### #32 — Fantech Revolver II WGP12 (`HID\VID_045E&PID_028E&IG_00`)
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/32 · `OPEN` (último comentario `edmroar-cpu` el 2026-12-20: *"problem still same, button rumble"* en v4.1)
- **Síntoma:** Sin input / botones mezclados en WGP12; cuerpo copiado de `#24`, pero HWID real es `045E:028E` (y en `#45` reportó comportamiento similar en v4.0/v4.1).
- **Evidencia disponible:** Comentarios de `#32` y `#45` (mismo usuario `edmroar-cpu`, probó hasta v4.1; aún no ha probado v5.0).
- **Archivo / función afectada:** `src/hid_parse.cpp` (`DecodePs3` guard para reportes cortos de 19 B `hasReportIds=0`), `src/usb_hid.cpp`.
- **Causa raíz:** En modo DInput (`2563:0575`) el reporte corto disparaba `DecodePs3`; en modo XInput `045E:028E` no se reclama globalmente para no romper mandos oficiales Xbox 360.
- **Cambio realizado:** v5.0 incluye la guarda de `DecodePs3` (ver `#45`) sin reclamar `045E:028E` globalmente.
- **Tests:** `test_v5_fixes` (`TestShanWan0575VsDs3` — 19 B ShanWan vs 49 B DS3).
- **Estado:** **Parcialmente corregido en código (modo DInput) / duplicado parcial de `#45`; pendiente de prueba de hardware y log en v5.0.**

### #33 — Mercusys MA530 (`2C4E:0115`, RTL8761BU) no encuentra firmware / atascado en INIT
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/33 · `OPEN` (`Shadow36017`, último comentario 2026-12-16 con log en v4.1)
- **Síntoma:** `[ERROR] [STORAGE] Unidad aun no montada tras 10 s` y `Firmware no encontrado (rtl8761bu_fw.bin)` aunque el archivo existía en `Hdd1:\Apps\AnyLink 360\firmware\`.
- **Evidencia disponible:** Log adjunto en `#33` y análisis idéntico confirmado en `#48`.
- **Archivo / función afectada:** `src/firmware_store.cpp` (`MapPathToNt`, `OpenFileNtStatus`, `FwStore_Open`, `FwStore_FindAnyFirmware`), `src/config_store.cpp` (`EnsureSymbolicLinkMounted` con `\System??\`), `src/bt_chipset_db.cpp` (`2C4E:0115`).
- **Causa raíz:** Los hilos de sistema de Xbox 360 (`ExCreateThread` flag `0x02`) resuelven letras por `\System??\`, no `\??\`; en v4.1 `FindFirmwarePath` solo usaba `fopen()` por letra de unidad.
- **Cambio realizado:** Ya en v5.0: `firmware_store.cpp` abre por rutas NT nativas (`\Device\Harddisk0\Partition1\...`, `\Device\Mass0..3\...`, `IntMu:`) + `config_store.cpp` monta `\System??\` + diagnóstico detallado `[BT-FW-STORE]`.
- **Tests:** `test_v5_fixes` (`TestFirmwareValidation`), `test_stability`.
- **Estado:** **Corregido en código; pendiente de prueba de hardware en v5.0.**

### #34 — Razer Wolverine V2 (`1532:0A29`) no encontrado en RGH Trinity (kernel 17349)
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/34 · `OPEN` (`eljefe0000`, 2026-12-15)
- **Síntoma:** En v3.0 parpadeaba; en v4.0 dejó de parpadear en Trinity con kernel 17349.
- **Evidencia disponible:** Log v4.0 en `#34`; sin respuesta tras v4.1.
- **Archivo / función afectada:** `src/usb_filter.cpp`, `src/ampjack/core/gip.c` (`simple_auth`), `src/ampjack/xbox/ampjack_bridge.cpp`.
- **Causa raíz:** Faltaba modo directo sin dirección DPC 17559 para kernel 17349 y autenticación simple GIP para `1532:0A29`.
- **Cambio realizado:** Ya en v5.0: `simple_auth`, modo directo 17349 e instrumentación `[RAZER-DIAG]` bajo `diag_verbose=1` (sin modificar `usb_filter.cpp`).
- **Tests:** `test_v5_fixes` (flag `diag_verbose=0` por defecto).
- **Estado:** **Instrumentado / corregido en código; pendiente de prueba de hardware y log `diag_verbose=1`.**

### #35 — DS4 en juegos Xbox Clásica (OG Xbox / XeFu), menú XBGuard y ASUS BT500
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/35 · `OPEN` (`L1GHTF0RC3`, 2026-12-14)
- **Síntoma:** DS4 sin Start en OG Xbox, mantener botón PS no abre apagado, menú XBGuard sin navegación; ASUS BT500.
- **Evidencia disponible:** Descripción en `#35` (v3.0, sin log adjunto).
- **Archivo / función afectada:** `src/hid_parse.cpp` (DS4 Options->Start `0x0010`, PS->Guide `0x0400`), `src/xinput_virtual.cpp` (ruta `XeFu` `0xFFFE07D2`), `src/firmware_store.cpp` (ASUS BT500).
- **Causa raíz:** En v3.0 faltaba soporte completo `XeFu` y el long-press Guide es limitación conocida del hook de sistema.
- **Cambio realizado:** Ya en v5.0: soporte OG Xbox/`XeFu` con vibración y prueba host de mapeo Start/Guide en DS4 USB y BT. Menú XBGuard y long-press Guide permanecen documentados / pendientes de log.
- **Tests:** `test_v5_fixes` (`TestDs4OgXboxStartAndGuide`).
- **Estado:** **Parcialmente corregido en código (OG Xbox + BT500); pendiente de prueba de hardware en consola real.**

### #36 — Dos mandos copia PS4 por Bluetooth: el segundo requiere re-emparejar tras reinicio
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/36 · `OPEN` (`mkmoneer`, 2026-12-15)
- **Síntoma:** Congelamiento cableado y desconexión BT cada 10 s resueltos en v4.1; el 1.er mando PS4 reconecta al instante pero el 2.º requiere re-emparejar tras reiniciar.
- **Evidencia disponible:** Confirmación del usuario en v4.1 (sin log del segundo mando).
- **Archivo / función afectada:** `src/config_store.cpp` (persistencia de `saved_count` y link keys vía NT), `src/bt_hid.cpp`, `src/usb_bt_driver.cpp`.
- **Causa raíz:** En v4.1 fallaba la persistencia temprana de `config.ini` cuando faltaba `\System??\` o al guardar múltiples link keys; algunos clones PS4 además solo almacenan una MAC host o exigen Link Key persistida.
- **Cambio realizado:** Persistencia NT de todas las link keys (`saved_0..N`) ya presente en v5.0.
- **Tests:** `test_stability`, `test_v5_fixes`.
- **Estado:** **Corregido en código (persistencia link keys) / pendiente de prueba de hardware con 2 mandos copia PS4.**

### #37 — Congelamiento cableado Xbox Series X (resuelto en v4.0) + mando Xbox Series X25 no encontrado por BLE en UB500 + menú XBGuard
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/37 · `OPEN` (`Africanized`, último comentario 2026-12-16 con logs v4.1)
- **Síntoma:** Cable ya funciona desde v4.0; por Bluetooth con TP-Link UB500 detecta auriculares pero no el Xbox Wireless Controller X25 (BLE). También reporta fallo del menú XBGuard.
- **Evidencia disponible:** `AnyLink360.log` y `manager.log` de v4.1 + análisis exacto BLE de `#48`.
- **Archivo / función afectada:** `src/ble_link.cpp`, `src/ble_gatt.cpp`, `src/ble_hogp.cpp`, `src/bt_stack.cpp`.
- **Causa raíz:** Los 6 bugs de protocolo BLE identificados en `#48` (Extended Scan mezclado con `LE_Create_Connection` legacy, flag PB `0b10` en lugar de `0b00` en canales LE, orden de bytes en SMP `c1`/`s1`, UUID `0x1812` inválido en Read By Group Type, falta de distribución de EncKey+IdKey, y reporte 16 B tratado con Report ID).
- **Cambio realizado:** Los 6 fixes BLE ya están integrados en `Versión 5.0` (legacy scan, PB=`0b00`, `BuildConfirm`/`BuildStk`, barrido de características GATT, `ContinueKeyDistribution`, reporte 16 B puro).
- **Tests:** `test_v5_fixes` (`TestBtAndBleFixes`).
- **Estado:** **Corregido en código (parte BLE; cable ya confirmado OK); pendiente de prueba de hardware en v5.0 (y seguimiento separado para menú XBGuard).**

### #38 — Flydigi Vader 4 Pro (USB/BT/Switch) & AICSemi AIC8800D80 (`368B:8D81`)
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/38 · `OPEN` (`Gazze05`, último comentario 2026-12-16)
- **Síntoma:** Vader 4 Pro funciona en DInput/Switch/dongle pero no en modo XInput `045E:028E`; adaptador combo Wi-Fi/BT AICSemi `368B:8D81` arranca en modo almacenamiento CD-ROM y el antiguo extractor rechazaba su firmware.
- **Evidencia disponible:** Reportes detallados con VID:PID de Linux y pruebas en v4.1.
- **Archivo / función afectada:** `src/usb_filter.cpp` (`UsbFilter_IsAicSemiStorage`), `src/usb_bt_driver.cpp` (observación pasiva `aicSemiObsPending`), `src/hid_parse.cpp`, `src/ble_hogp.cpp`.
- **Causa raíz:** AICSemi `368B:8D81` requiere mode-switch de almacenamiento no soportado de forma segura en Xbox 360; Vader 4 Pro en modo XInput expone `045E:028E` (excluido por seguridad).
- **Cambio realizado:** Ya en v5.0: Vader 4 Pro soportado en DInput/2.4 GHz (interfaz 2 + Home), BLE (fallback 15 B) y Switch Pro handshake; detección pasiva AICSemi con mensaje claro en el Manager (`"AICSemi modo almacenamiento (no soportado)"`), sin inventar mode-switch.
- **Tests:** `test_v5_fixes` (`TestColdBootAllowlistAndAicSemi`).
- **Estado:** **Vader 4 Pro corregido en código (DInput/BLE/Switch, pendiente confirmación v5.0); AICSemi = no soportado (límite de hardware documentado).**

### #40 — Flydigi Direwolf 4 (receptor 2.4 GHz / cable) reconocido pero sin input
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/40 · `OPEN` (`Galaazzz`, último comentario 2026-12-16 en v4.1)
- **Síntoma:** En modo XInput (`045E:028E`) aparece como jugador pero no responde ningún botón ni stick.
- **Evidencia disponible:** Pruebas en v3.0, v4.0 y v4.1 (HDD externo USB).
- **Archivo / función afectada:** `src/usb_filter.cpp`, `src/usb_hid.cpp`, `src/usb_bt_driver.cpp` (`[FLYDIGI-DIAG]`).
- **Causa raíz:** En modo XInput cambia a `045E:028E` (compartido con mandos Xbox 360 nativos, no reclamable globalmente sin romper mandos oficiales).
- **Cambio realizado:** Ya en v5.0: ruta DInput `04B4:2412` + diagnóstico `[FLYDIGI-DIAG]` (máx. 10 líneas, bajo `diag_verbose=1`). No se reclama `045E:028E`.
- **Tests:** `test_v5_fixes` (`04B4:2412` en allowlist, `045E:028E` rechazado).
- **Estado:** **Instrumentado / límite de modo XInput documentado; pendiente de prueba en modo DInput y log `diag_verbose=1`.**

### #42 — Almacenamiento de configuración nunca resuelve en arranque (Corona 4GB RGH)
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/42 · `OPEN` (`avshalombegler`, 2026-12-15)
- **Síntoma:** `[STORAGE] Unidad aun no montada tras 10 s`; `config.ini` ignorado y dispositivos/link keys perdidos al reiniciar.
- **Evidencia disponible:** Log detallado en `#42` (v4.0) y explicación exacta `\System??\` confirmada en `#48`.
- **Archivo / función afectada:** `src/config_store.cpp` (`EnsureSymbolicLinkMounted` crea `\System??\` + `\??\`, lectura/escritura NT directa).
- **Causa raíz:** Hilos de sistema requieren `\System??\` en lugar de `\??\`.
- **Cambio realizado:** Ya en v5.0: lectura/escritura NT + symlink `\System??\` + soporte kernel 17511.
- **Tests:** `test_v5_fixes`, `test_time_layout`.
- **Estado:** **Corregido en código; pendiente de prueba de hardware por el autor en v5.0.**

### #43 — Clon CSR8510 (`0A12:0001`): `HCI_Reset` sin respuesta en arranque en frío
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/43 · `OPEN` (`avshalombegler`, 2026-12-15)
- **Síntoma:** En frío `HCI_Reset` devuelve `0xC0051004` / `0xC0051011`, el driver queda atascado en `INIT` y ni siquiera reconectar físicamente lo recupera.
- **Evidencia disponible:** Log completo de 5 arranques en `#43` (v4.0).
- **Archivo / función afectada:** `src/usb_bt_driver.cpp`, `src/bt_recover_policy.h`, `src/bt_notify_policy.h`.
- **Causa raíz:** En v4.0 el attach directo en frío no hacía `UsbdResetDevice` quirúrgico primero y no limpiaba el nodo obsoleto al agotarse los reintentos.
- **Cambio realizado:** Ya en v5.0: `UsbdResetDevice` quirúrgico primero, cierre limpio del nodo obsoleto, tope de 3 ciclos + cooldown real + notificación localizada `LT_BT_RECONNECT_ADAPTER` + reset de estado en hotplug.
- **Tests:** `test_stability` (`BtRecoverPolicy`, `BtNotifyPolicy`).
- **Estado:** **Corregido en código; pendiente de prueba de hardware en v5.0.**

### #44 — DualSense / DualSense Edge por cable desconectan aleatoriamente + TP-Link UB400 V2 (`2357:0604`)
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/44 · `OPEN` (`senwelll`, último comentario 2026-12-16 en v4.1)
- **Síntoma:** (1) DualSense / Edge (`054C:0CE6` / `0DF2`) se desconectan 1 s y reconectan por USB, llegando a congelar la consola; (2) TP-Link UB400 V2 (`2357:0604`, RTL8761BU) no cargaba firmware con el antiguo "Firmware-only upload".
- **Evidencia disponible:** Logs v4.0 y v4.1 en `#44`.
- **Archivo / función afectada:** `src/config_store.cpp` (`ds4AudioEnabled = false`), `src/usb_audio.cpp` (omite isoch IN mic en `054C:0CE6/0DF2`), `src/firmware_store.cpp`, `installer/src/AnyLink360Installer.cs`.
- **Causa raíz:** Reclamo simultáneo de UAC1 + isoch IN de micrófono en DualSense desestabilizaba USB; nombres `bt_2357_0604_*` y letras sin `\System??\` impedían cargar firmware.
- **Cambio realizado:** Ya en v5.0: `ds4_audio_enabled=0` por defecto, isoch IN omitido en DualSense, nombres canónicos + `\System??\` + NT en `firmware_store.cpp`, y eliminada la opción "Firmware-only upload" del instalador PC.
- **Tests:** `test_v5_fixes` (`!cfg.ds4AudioEnabled`, `TestFirmwareValidation`).
- **Estado:** **Corregido en código; pendiente de prueba de hardware en v5.0.**

### #45 — Fantech Revolver II WGP12 (`045E:028E` / `2563:0575`): botones mezclados / múltiples botones pulsados
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/45 · `OPEN` (`edmroar-cpu`, último comentario 2026-12-18: *"Problem still same on 4.1"*)
- **Síntoma:** Los 4 LEDs quedan encendidos y pulsar un botón activa múltiples botones a la vez.
- **Evidencia disponible:** Log v4.0 en `#45`; usuario aún no ha probado v5.0.
- **Archivo / función afectada:** `src/hid_parse.cpp` (`Hid_DecodeGamepad` guarda de `DecodePs3`).
- **Causa raíz:** Reportes cortos de 19 B con `byte[0] == 0x01` (`hasReportIds == 0`) disparaban `DecodePs3` interpretando ejes `0x80` como botones fantasma.
- **Cambio realizado:** Ya en v5.0: guarda de `DecodePs3` para reportes sin Report ID.
- **Tests:** `test_v5_fixes` (`TestShanWan0575VsDs3`).
- **Estado:** **Corregido en código (ruta DInput 19 B); pendiente de prueba de hardware en v5.0.**

### #46 — Mando Xbox Series X|S no encontrado con Realtek `2550:8761`
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/46 · `OPEN` (`AikyDJ`, último comentario 2026-12-15 en v4.1)
- **Síntoma:** En v4.0 el MAC BLE aparecía en log pero no en la lista del Manager; en v4.1 ni siquiera aparecía en el log al escanear.
- **Evidencia disponible:** Logs v4.0 y v4.1 en `#46` + causa raíz y parche verificados en `#48`.
- **Archivo / función afectada:** `src/ble_link.cpp`, `src/ble_gatt.cpp`, `src/ble_hogp.cpp`, `src/bt_stack.cpp`.
- **Causa raíz:** Extended Scan introducido en v4.1 rompió el escaneo/conexión BLE en RTL8761BU (`Command Disallowed` al mezclar con `LE_Create_Connection` legacy), sumado a los otros 5 fallos BLE de SMP/GATT/PB.
- **Cambio realizado:** Todos los fixes BLE ya están en `Versión 5.0` (legacy scan con `filter_duplicates=0`, fusión `ADV_IND`+`SCAN_RSP`, PB=`0b00`, SMP `c1`/`s1` + distribución de claves, GATT `0x2803`).
- **Tests:** `test_v5_fixes` (`TestBtAndBleFixes`).
- **Estado:** **Corregido en código; pendiente de prueba de hardware en v5.0.**

### #47 — ASUS BT500 atascado en INIT (RGH3, v4.1)
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/47 · `OPEN` (2026-12-16)
- **Síntoma:** ASUS USB-BT500 (RTL8761B) pasa `HCI_Reset OK` pero nunca sale de `INIT` (`Firmware no encontrado`).
- **Evidencia disponible:** `AnyLink360.log` y `manager.log` de v4.1.
- **Archivo / función afectada:** `src/firmware_store.cpp`, `src/config_store.cpp`, `src/usb_bt_driver.cpp` (`ReloadFirmware`).
- **Causa raíz:** Muy probable misma causa raíz `\System??\` / rutas NT de `#48` o archivos ausentes/no canónicos; queda etiquetado como instrumentado hasta confirmar con log `[BT-FW-STORE]` en v5.0.
- **Cambio realizado:** Ya en v5.0: apertura NT en `firmware_store.cpp`, `\System??\` en `config_store.cpp`, diagnóstico `[BT-FW-STORE]` por raíz/candidato y `[X] VERIFICAR PLUGIN` en Manager.
- **Tests:** `test_v5_fixes` (`TestFirmwareValidation`).
- **Estado:** **Instrumentado / corrección de rutas NT aplicada; causa raíz en esa consola pendiente de confirmación con log v5.0.**

### #48 — Realtek firmware nunca encontrado en RGH/XeUnshackle (TP-Link UB600 `37AD:0600` y UGREEN `2B89:6275`) + 6 bugs BLE
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/48 · `OPEN` (2026-12-16, con análisis técnico completo de `ANmatri`)
- **Síntoma:** (1) Firmware `rtl8761bu_fw.bin` nunca encontrado porque las letras de unidad no resolvían en hilos de sistema; (2) `2B89:6275` reportaba `READY` sin firmware; (3) mando Xbox Series BLE no conectaba.
- **Evidencia disponible:** Logs completos y verificación en consola real de `ANmatri` (parche binario equivalente en v4.1).
- **Archivo / función afectada:** `src/config_store.cpp` (`\System??\`), `src/firmware_store.cpp` (NT), `src/bt_chipset_db.cpp` (`2B89:6275`), `src/bt_chipset_realtek.cpp` (rechazar READY si falta FW), `src/ble_link.cpp`, `src/ble_gatt.cpp`, `src/ble_hogp.cpp`, `src/bt_stack.cpp`.
- **Causa raíz:** `\??\` en vez de `\System??\` para hilos de sistema + los 6 bugs de protocolo BLE.
- **Cambio realizado:** Todos los fixes ya integrados en `Versión 5.0`.
- **Tests:** `test_v5_fixes` (`TestFirmwareValidation`, `TestBtAndBleFixes`).
- **Estado:** **Corregido en código; pendiente de confirmación de los autores en el binario compilado v5.0.**

### #49 — Mando Xbox One 1537 no empareja / sin respuesta con Xbox Wireless Adapter Gen 2 (`045E:02FE`)
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/49 · `OPEN` (`kslaoalpa`, último comentario 2026-12-18: *"it paired but no button react and doesn't recognize"*)
- **Síntoma:** El mando original Xbox One (modelo 1537) empareja con el adaptador Gen 2, pero ningún botón responde.
- **Evidencia disponible:** Comentario y foto del usuario (sin log `diag_verbose=1`).
- **Archivo / función afectada:** `src/ampjack/core/gip_rsa.h`, `src/ampjack/core/gip.c`, `tests/host/test_v5_fixes.cpp`, `tests/host/rsa_v1_vector.h`.
- **Causa raíz:** El mando 1537 usa autenticación **GIP v1 (RSA-2048 PKCS#1 v1.5)**; antes `gip.c` solo implementaba v2 (ECDH) y rechazaba v1.
- **Cambio realizado:** Handshake GIP v1 RSA portado de `xone` (auditado línea a línea hoy contra `dlundqvist/xone/auth/auth.c`: tamaños, `HOST_HELLO`, `CLIENT_HELLO`, `CLIENT_CERTIFICATE`, `HOST_SECRET`, `HOST_FINISH`, `CLIENT_FINISH`, PRF `"Master Secret"`, orden del transcript). **Mejora aplicada hoy:** `gip_rsa_find_pubkey_in_cert()` valida cada candidato con `gip_rsa_parse_der()` para evitar falsos positivos ante secuencias `30 82 01 0A` previas en el certificado, y registra logs claros `xa_log` en error/envío de `HOST_SECRET`. v2 ECDH intacto.
- **Tests:** `test_v5_fixes` (`TestGipAuthV1Rsa`: 6 checks — vector RSA-2048 byte a byte, rechazo de padding 0, escaneo de certificado con señuelo `30 82 01 0A`, clave truncada y NULL).
- **Estado:** **Corregido en código (auditado vs xone); pendiente de prueba de hardware con mando 1537 real.**

### #50 — TP-Link UB5A (log real: UB500 `2357:0604`) atascado en INIT
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/50 · `OPEN` (2026-12-17)
- **Síntoma:** `HCI_Reset OK`, falla al encontrar `rtl8761bu_fw.bin`, queda en `OFF`/`INIT`. El log adjunto es de un UB500 `2357:0604` (no UB5A).
- **Evidencia disponible:** `AnyLink360.log` y `manager.log` de v4.1.
- **Archivo / función afectada:** `src/firmware_store.cpp`, `src/config_store.cpp`, `installer/src/AnyLink360Installer.cs`.
- **Causa raíz:** Mismo patrón de `#44`/`#47`/`#48` (rutas/letras de unidad sin `\System??\` o nombres no canónicos).
- **Cambio realizado:** Apertura NT + `\System??\` + diagnóstico `[BT-FW-STORE]` + eliminación de "Firmware-only upload" en instalador PC.
- **Tests:** `test_v5_fixes` (`TestFirmwareValidation`).
- **Estado:** **Instrumentado / corrección de rutas NT aplicada; causa raíz pendiente de confirmación con log v5.0.**

### #51 — Razer Wolverine V2 deja de responder al abrir un juego
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/51 · `OPEN` (2026-12-18)
- **Síntoma:** Conecta en dashboard, pero al iniciar un juego el LED sigue encendido y no registra ninguna entrada.
- **Evidencia disponible:** Reporte breve sin log adjunto.
- **Archivo / función afectada:** `src/ampjack/xbox/ampjack_bridge.cpp` (`[RAZER-DIAG]`, `[TITLE-BEFORE]`, `[TITLE-AFTER]`).
- **Causa raíz:** Sin determinar hasta recibir log `diag_verbose=1` con el estado USB/XInput antes y después del cambio de título.
- **Cambio realizado:** Ya en v5.0: instrumentación segura bajo `diag_verbose=1` (escrita desde `AmpJack_TickPassive()`, sin I/O en `UpdateTitleGate`). Filtro USB intacto.
- **Tests:** `test_v5_fixes` (`diag_verbose=0` por defecto).
- **Estado:** **Instrumentado; pendiente de log `diag_verbose=1` y prueba de hardware.**

### #52 — Xbox Series S/X no encontrados en TP-Link UB500 BT 5.4 + JBL Go 5 no conecta
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/52 · `OPEN` (2026-12-20)
- **Síntoma:** (1) Mandos Xbox Series no aparecen al escanear en UB500; (2) JBL Go 5 (`74:68:59:8D:86:76`) entra en bucle `Timeout esperando conexion/AVDTP (estado=1 avdtp=0)`.
- **Evidencia disponible:** Log parcial v4.1 pegado en el issue.
- **Archivo / función afectada:** `src/ble_link.cpp`, `src/ble_gatt.cpp`, `src/ble_hogp.cpp`, `src/bt_stack.cpp` (parada de escaneo LE antes de `HCI_Create_Connection` + fallo rápido solo en `0x0405`).
- **Causa raíz:** En v4.1 el escaneo LE extendido interfería con BLE y con el paging BR/EDR (`HCI_Create_Connection`) hacia altavoces A2DP.
- **Cambio realizado:** Ya en v5.0: legacy scan con deduplicación, parada de LE antes de BR/EDR y los 6 fixes BLE de `#48`.
- **Tests:** `test_v5_fixes` (`TestBtAndBleFixes`).
- **Estado:** **Corregido en código; ambos síntomas pendientes de prueba de hardware en v5.0.**

### #53 — Dongle ShanWan "Twin" 2.4 GHz (`2563:0555 -> 0810:0001`) falla enumeración USBD del kernel
- **URL / Estado GitHub:** https://github.com/Tupapa2712/AnyLink360/issues/53 · `OPEN` (2026-12-20)
- **Síntoma:** El dongle nunca llega a `MatchDevice` (`hid=0`).
- **Evidencia disponible:** Análisis detallado en RAM con Xbdm: en fase 1 (`2563:0555`), `xboxkrnl` envía `GET_DESCRIPTOR(config, wLength=0x150)` y el dongle rechaza esa longitud; tras 4 reintentos USBD hace `CLEAR_FEATURE(PORT_ENABLE)`.
- **Archivo / función afectada:** `xboxkrnl.exe` (`0x800D76AC`, previo a cualquier callback de AnyLink).
- **Causa raíz:** Limitación del kernel USBD 17559 anterior a `MatchDevice`. El autor propuso un parche de code-cave en RAM del kernel (`0x80161120`), pero modificar código de enumeración global de USBD viola las reglas de seguridad de AnyLink 360 (riesgo de regresión USB global).
- **Cambio realizado:** Ninguno (parche de kernel rechazado por seguridad; `0810:0001` cableado ya funciona).
- **Tests:** N/A.
- **Estado:** **No soportado / límite del kernel documentado (no se aplica parche de RAM global por seguridad).**

---

## 3. Resumen de Issues Cerrados en GitHub (32)

| # | Fecha | Título | Causa raíz / Resolución | Estado final |
|---:|---|---|---|---|
| `#1` | 2026-12-02 | iPega 9067 no aparece/cable | Soporte HID/BT añadido en v2–v4 | Cerrado / resuelto |
| `#2` | 2026-12-02 | Freeze al conectar mando cableado | Corregido en motor HID USB v2–v4 | Cerrado / resuelto |
| `#3` | 2026-12-02 | 8BitDo Ultimate 2 2.4GHz dock/Aurora | Estabilidad HID y ejes en Aurora v4 | Cerrado / resuelto |
| `#4` | 2026-12-02 | DS4 sin input & A2DP en CSR8510 | Corregido en v1.1–v4 | Cerrado / resuelto |
| `#5` | 2026-12-02 | It doesn't work anymore | Reescritura de estabilidad v3.0 | Cerrado / resuelto |
| `#6` | 2026-12-02 | Adaptador Game Stick | Reporte positivo de compatibilidad | Cerrado (informativo) |
| `#7` | 2026-12-02 | Audífonos Xiaomi no reconocidos | Mejoras escaneo/A2DP v4 | Cerrado / resuelto |
| `#8` | 2026-12-03 | Luz roja en v1.2.0 | Eliminados parches/errores de v1.2 | Cerrado / resuelto |
| `#9` | 2026-12-03 | Aurora/XeXMenu/DashLaunch no lanzan | Corregido en v3–v4 | Cerrado / resuelto |
| `#10` | 2026-12-03 | Conflicto UsbdSecPatch en NAND | Ver `#39`/`#41`: compatibilidad resuelta en v4.1 | Cerrado / resuelto |
| `#11` | 2026-12-03 | Falcon ABadAvatar bloquea USB/MU + DS3 LEDs | Exclusión estricta `0x08` Mass Storage + pairing DS3 | Cerrado / resuelto |
| `#12` | 2026-12-03 | JasperBB ABadAvatar E71 / sin HDD | Fix E71, rutas dinámicas y estabilidad v3–v5 | Cerrado / resuelto |
| `#13` | 2026-12-04 | E71 al poner plugin en USB exploit | Documentado + fix E71 en v3–v4 | Cerrado / resuelto |
| `#14` | 2026-12-04 | Conflicto Wi-Fi v1.2.0 | Exclusión estricta `0x045E` y fin de rescan OHCI | Cerrado / resuelto |
| `#15` | 2026-12-05 | Añadir Xbox One cableado | Integrado vía AmpJack GIP (v3+) | Cerrado / resuelto |
| `#16` | 2026-12-05 | Congelado al conectar PS4 por cable | Corregido en `usb_hid.cpp` (v3–v4) | Cerrado / resuelto |
| `#17` | 2026-12-06 | Botón Start en Aurora y juegos (BT P1) | Corregido en `xinput_virtual.cpp` | Cerrado / resuelto |
| `#18` | 2026-12-06 | Realtek `2550:8761` no escaneaba | Confirmado funcionando por `AikyDJ` en v4 | Cerrado (verificado consola) |
| `#19` | 2026-12-10 | Créditos comunitarios | Créditos/Thanks formalizados en README | Cerrado (informativo) |
| `#20` | 2026-12-11 | Plugin no funciona (conflicto Godstix) | Conflicto de plugins documentado y limpiado en instalador | Cerrado / resuelto |
| `#21` | 2026-12-12 | PS4 luz azul parpadeando | Mejoras reconexión/SSP BT v4 | Cerrado / resuelto |
| `#22` | 2026-12-12 | PS5/Xbox One cable sin input en XeUnshackle | Confirmado funcionando por `ExplosiveGeek77` | Cerrado (verificado consola) |
| `#23` | 2026-12-12 | Soporte TP-Link UB500 | Firmware RTL8761BU incluido | Cerrado / resuelto |
| `#25` | 2026-12-12 | GameSir Cyclone 2 + GuliKit Hyperlink 2 | Soporte 2.4 GHz añadido en v3.0 | Cerrado / resuelto |
| `#26` | 2026-12-12 | Manager "plugin not detected" al guardar | Fix IPC + versión sincronizada en v3.0+ | Cerrado / resuelto |
| `#27` | 2026-12-13 | Weird Trinity glitch (`launch.ini` en Usb0) | Confirmado resuelto por `WickedSnow` | Cerrado (verificado consola) |
| `#28` | 2026-12-13 | Freeze en logo Jasper RGH3 | Boot guard + estabilidad de arranque v4.0 | Cerrado / resuelto |
| `#29` | 2026-12-14 | Manager activo pero falla al guardar (v3.0) | Fix IPC/log/instalador v3–v4 | Cerrado / resuelto |
| `#30` | 2026-12-14 | Plugin Active - Not Detected + guitarras RB | Fix IPC + Modo Guitarra en v5.0 | Cerrado / resuelto |
| `#31` | 2026-12-14 | CSR 4.0 Mini USB BT not ready | Ver `#43` (recuperación en frío v5.0) | Cerrado (seguido en `#43`) |
| `#39` | 2026-12-15 | UsbdSecPatch en NAND con J-Runner | Confirmado resuelto por `hj442257jjk` en v4.1 | Cerrado (verificado consola) |
| `#41` | 2026-12-15 | Consulta UsbdSecPatch en NAND (chino) | Duplicado de `#39`, resuelto en v4.1 | Cerrado (duplicado `#39`) |

---

## 4. Auditoría de Reportes de Reddit (`r/360hacks`, `r/xbox360`, `r/XboxModding`)

> **Nota de acceso:** La API JSON pública directa de `reddit.com` respondió `HTTP 403 Forbidden` al cliente automatizado; los hilos públicos indexados de `r/360hacks` y `r/XboxModding` se consultaron vía búsqueda web y se cruzaron con los reportes documentados de las publicaciones v2.0–v4.1.

| Reporte comunitario (Reddit) | Subreddit / periodo | Síntoma reportado | Estado en `Versión 5.0` |
|---|---|---|---|
| **Conflictos de plugins antiguos y `launch.ini` en `Usb0:` (ABadAvatar)** | `r/360hacks` (dic 2026, posts v3.0–v4.1) | Usuarios con `UsbdSecPatch`/`hiddriver`/Godstix o con `launch.ini` en `Hdd1:` en lugar de `Usb0:` sufrían bloqueos o plugin inactivo. | **Corregido en código / instalador v5.0:** el instalador conserva plugins no conflictivos, limpia solo los conflictivos si se marca, y escribe `Usb0:\launch.ini` en ABadAvatar. |
| **Instalación en consola Slim sin HDD interno (solo `Usb0:`)** | `r/360hacks` (dic 2026) | Usuarios sin disco interno no podían instalar ni cargar config/firmware. | **Corregido en código (v5.0):** rutas dinámicas + confirmación explícita en instalador para `Usb0:` + apertura NT `\Device\Mass0`. |
| **Audio USB inalámbrico 2.4 GHz UAC 1.0 doble canal (RIG 800 HX) y UGREEN CM748 (`33FA:0010`)** | `r/360hacks` (dic 2026) | Petición de soporte para auriculares 2.4 GHz UAC1 en modo PC y adaptador BT 5.4 Barrot BR8554 (`33FA:0010`). | **Corregido en código (v3.0–v5.0):** soporte UAC1 y perfil `33FA:0010` presentes; pendiente de confirmación en hardware por el usuario. |
| **Idioma polaco con signos `??`** | `r/360hacks` (dic 2026) | Letras con diacríticos polacos mostraban `??` en el Manager. | **Corregido en código:** transliteración ASCII limpia verificada en `test_time_layout` / `lang.cpp`. |
| **GameSir G7 Pro / Super Nova / Xiaomi Mi Gamepad / Steam Controller / Guitarras** | `r/360hacks` & `r/XboxModding` (dic 2026) | Peticiones de soporte y mapeos rotos (Steam Controller, Xiaomi `0x04`, guitarras con stick izquierdo atascado). | **Corregido en código (v5.0):** máscaras Steam Controller corregidas (+36 checks), decodificador Xiaomi `0x04` (+40 checks), Modo Guitarra genérico (+11 checks). Pendiente de prueba en hardware. |
| **Bluetooth OFF sin adaptador** | `r/360hacks` (dic 2026) | Confusión creyendo que Bluetooth OFF era un bug cuando no había dongle conectado. | **Documentado claramente** en README, Manager y post de Reddit: Bluetooth es opcional. |

---

## 5. Auditoría de Ethernet USB (Prioridad 1 — Evidencia de Logs Reales)

### Evidencia analizada (archivos conservados intactos)
- `%USERPROFILE%\Desktop\AnyLink360.log` (build `20261220-1916+40165194`, 2 arranques).
- `%USERPROFILE%\Desktop\manager.log` (Speedtest: timeouts antes de enlace Ethernet, 23–25 Mbps / 2–6 ms tras enlace activo).

### Causa raíz observada en arranque en frío (`[ENET-COLD]`)
1. En ambos arranques, `RootHub c=1` (`0xE1EBF980`) expone **dos** nodos `VID=0x0BDA PID=0x8153 cls=0x00/00/00`: `p=3` (`0xE1EBF9A0`) y `p=4`.
2. `EnetColdScanHubPorts` (`src/usb_enet_bridge.cpp`) se detenía en el **primer** nodo coincidente (`p=3`, `0xE1EBF9A0`) sin comprobar `dev->DriverObject == NULL`. Luego `EnetColdRevalidateAndResolveNode()` fallaba 3/3 intentos con `motivo=nodo ya reclamado` sin inspeccionar `p=4` ni registrar qué `DriverObject` ocupaba el nodo.
3. En hotplug físico (~77 s y ~205 s), `UsbdAddDeviceCb` recibió el nodo de interfaz `0xE1EBF9D0` (`+0x30` respecto a `0xE1EBF9A0`), `RTL8153` completó `InitStage=61` y activó `NicInterfaceFlags 0x03 -> 0x0B`.
4. **Hipótesis principal para `drv != NULL` en `p=3`:** en Xbox 360 USBD (17559), un dispositivo con `bDeviceClass == 0x00` se vincula en su nodo padre al objeto estático interno `UsbdInterfaceLevelDriverObject` del kernel, aunque ningún driver de interfaz haya reclamado sus hijos. **Conforme a la regla de seguridad 0.1, NO se fuerza reset ni reoferta sobre un nodo con `DriverObject != NULL`** hasta confirmar con el nuevo diagnóstico exacto si `drv=` corresponde a `UsbdInterfaceLevelDriverObject` y si `p=4` está libre o reclamado.

### Cambios seguros aplicados hoy (Ethernet)
1. **`src/usb_enet_logic.h` + `src/usb_enet_bridge.cpp` (`EnetColdScanHubPorts`):**
   - Nueva política pura `UsbEnetColdRetryPolicy::CanSelectColdScanNode(descriptorCandidate, driverObjectNull)`.
   - Al encontrar un nodo Ethernet allowlist con `DriverObject != NULL`, se registra diagnóstico seguro de solo lectura (`drv=`, `ext=`, `ourDrv=`, `loc=`, `type=`, `parent=`, `child=`, `sib=`, `inUnrec=`) y **se continúa el escaneo** del resto de puertos/hubs por si otro nodo allowlist (p. ej. `p=4`) está libre (`DriverObject == NULL`). Si todos están reclamados, cierra con **0 resets**.
2. **`src/usb_enet_hooks.cpp` (`UsbEnetHooks_DrainTrace`, `DeactivateInterface`, `Remove`):**
   - Reinicia `g_traceLastAttach` y `g_traceLastLink` al desactivar/retirar la interfaz para que `NicGetLinkState observado` vuelva a registrarse tras reconectar.
3. **`src/usb_enet_bridge.cpp` (`UsbEnetWorkerThreadProc`):**
   - Registro pasivo de solo lectura de transiciones de `g_UsbEnet.LinkState` (`[ENET] Estado de enlace: 0x... -> 0x... (up=..., speed=... Mbps, duplex=..., rx=..., tx=...)`) para diagnosticar el síntoma de "enlace caído" / reconexión de cable sin modificar hooks NIC ni registros PHY.

### Propuesta escrita (NO implementada por seguridad hasta validar log)
Si el próximo `AnyLink360.log` confirma que en arranque en frío `p=3` y `p=4` tienen `drv == UsbdInterfaceLevelDriverObject` (puntero fijo del kernel 17559) con `child != 0xFF` y **ningún** nodo hijo reclamado por otro driver (`child.DriverObject == NULL`), entonces podrá evaluarse de forma acotada y fail-closed reconocer explícitamente `UsbdInterfaceLevelDriverObject` verificando que todos los hijos del nodo allowlist estén libres y `inUnrec == 1`. Hasta tener esa evidencia real en el log, se mantiene el comportamiento 100 % fail-closed (0 resets sobre nodos reclamados).

---

## 6. Verificación de Cambios Previos de Hoy (Sin Regresiones)

- **GIP v1 RSA (`#49`):** Auditado línea a línea contra `dlundqvist/xone/auth/auth.c`. Tamaños de paquetes, PRF `"Master Secret"`, `"Host Finished"`, `"Device Finished"`, transcript SHA-256 y ACK coinciden 100 %. Endurecida la búsqueda de clave pública en certificado (`gip_rsa_find_pubkey_in_cert`) + logs `xa_log`. v2 ECDH intacto.
- **Instalador PC (`installer/src/AnyLink360Installer.cs`):** Verificada la eliminación completa de "Firmware-only upload" (0 referencias residuales, 68 índices alineados en los 7 idiomas, `pnlSourceGroup` sin solapamiento). Confirmado que la instalación normal sigue copiando los 60 firmwares canónicos y el firmware opcional del Xbox Wireless Adapter (`02FE`/`02E6`) desde Microsoft con verificación SHA-256.
- **Suites host (1.200 checks, 0 fallos):** `test_time_layout` 512, `test_stability` 207, `usb_enet_test` 296 (+5), `test_v5_fixes` 174 (+3), `test_guitar_mode` 11.
