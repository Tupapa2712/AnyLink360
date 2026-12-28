# Reglas AnyLink 360 Wi-Fi (fases W0 a W9, rama `wifi`)

Siguen vigentes las de `docs/REGLAS_v6.md`, salvo "Wi-Fi USB y #57 fuera de la 6.0", levantada
para esta rama. El issue #57 no se comenta ni se cierra.

## Código y licencias

- Código nuevo propio: cabecera `SPDX-License-Identifier: GPL-3.0-or-later`. Código portado: la
  licencia y el copyright de su origen.
- Se puede portar, conservando copyright y aviso: rtw88 (se elige BSD-3-Clause de su licencia
  doble), mt76 (BSD-3-Clause-Clear), hostap/wpa_supplicant (BSD-3-Clause), y micro-ecc y sha256 que
  ya están en `src/ampjack`.
- Prohibido copiar código de: mac80211 y cfg80211 de Linux, rtl8xxxu, mt76x0, drivers de fabricante
  de terceros (morrownr y similares), rtw89 hasta verificar su licencia, `src/usb_enet`
  (GPL-2.0-only) y el fork de HG-ERIK. Leer para entender hechos del hardware está bien; copiar
  texto no.
- AIC8800: licencia sin aclarar. Su código va solo en `src/wifi/aic8800/` y
  `src/bt_chipset_aic.cpp`, con una cabecera que diga su procedencia y "licencia sin aclarar, ver
  docs/LICENCIAS_v6.md", y solo se compila con `ANYLINK_WIFI_AIC=1` (activo en las builds de
  prueba). Su firmware nunca entra en el repositorio. Desde W9 (decisión del autor, 2026-12-25) va en el
  paquete, tomado de `firmware\aic8800\` (ignorada por git) y comprobado con
  `scripts\aic8800_fw.sha256`; licencia de redistribución pendiente antes de publicar. Se carga de
  `AnyLink\firmware\aic8800\` (si el usuario lo puso) o de `Apps\AnyLink 360\firmware\`.
- Firmware Realtek y MediaTek de linux-firmware: se incluye con su archivo `LICENCE.*` en
  `licenses\`. Un texto de licencia nuevo se añade también a `scripts\pack_lib.ps1` y a
  `LICENSES` de `scripts/verify_release.py` (leer antes su `WIFI_RE`).
- Créditos en cada fase: todo autor de código, firmware, documentación o idea que se use (rtw88,
  mt76, hostap, AICSemi y Radxa, PlasticBand, NinjaStyle82, forks) queda en `CREDITS.md`,
  `docs/THIRD_PARTY_NOTICES.txt` (no crear otro `.md`), la sección de créditos de `README.md` y
  `RELEASE_NOTES_v6.0.md` local, con su licencia y enlace.
- Referencias clonadas en `C:\anylink_ref\` (fuera del repositorio, nunca en un commit; solo leer,
  no ejecutar): https://github.com/lwfinger/rtw88, https://github.com/openwrt/mt76,
  https://github.com/radxa-pkg/aic8800 y hostap de https://w1.fi/.

## Seguridad de lo que ya funciona

- Nada de Wi-Fi puede romper mandos, Bluetooth, USB Ethernet ni audio. Todo lo nuevo va detrás de
  `wifi=0` (por defecto) en `config.ini`.
- Sin stubs ni funciones simuladas; lo no probado en consola se marca "sin verificar en consola".
- El plugin vive en una región fija (0x91D00000): no meter en la imagen tablas o firmware que puedan
  cargarse de disco; anotar el tamaño de los `.xex` antes y después.
- Compilador del XDK: C++03 (sin `auto`, `nullptr` ni lambdas). El `KEVENT` del SDK es más pequeño
  que el real (ver `BtWorkerKevent`).
- Ordinales IPC: 86 guitarras, 87 `AnyLink360_WifiGet`, 88 `AnyLink360_WifiInfo`, 89 `AnyLink360_WifiList`, 90 `AnyLink360_WifiDo`, 91 `AnyLink360_SafeBoot`, 92 `AnyLink360_PadMap`, 93 `AnyLink360_GetEmuPads`; los nuevos siguen desde 94.

## Cierre de fase (WN)

a. Añadir las pruebas nuevas a `tests\host\run_host_tests_msvc.cmd` y ejecutar el runner entero:
   0 fallos, y las suites no tocadas con los mismos conteos. Resultado en
   `build\host_msvc\resultado.txt`; buscar `BUILD_FAIL` en el texto (no cambia el código de salida) y
   copiarlo a `build\wN\`.
b. Sellar el build (`scripts\stamp_build_id.ps1`) después del último cambio de `src` y compilar
   `manual_build.bat`, `manual_build_xeunshackle.bat`, `manual_build_peerpressure.bat` (en serie:
   comparten `Release\`) y, en otra cadena, `build\xboxtls_check.bat` (en lugar de
   `manual_build_xboxtls.bat`), `manual_build_manager.bat` y `manager_xex.bat`. Cada uno marca
   `BUILD_OK_*` o `MANAGER_*_OK`, sin warnings nuevos graves (base: 17 por variante, 10 XboxTLS,
   0 Manager). Logs en `build\wN\`. Comprobar `stamp_build_id.ps1 -VerifyOnly` al final. Los `.bat`
   mantienen `xextool -c b`.
c. Sección "Wi-Fi WN" en `PRUEBA_v6.0_XBOX360\PRUEBAS_Y_LOGS.md` (ignorada por git): pasos en
   consola, línea de log que hay que buscar y qué ajuste apagar si falla.
d. Autorrevisión del `git diff` completo: errores, textos sin los 7 idiomas, stubs, código copiado de
   fuentes prohibidas, créditos que falten, ajustes sin valor por defecto seguro, cambios fuera de la
   fase. Corregir y repetir a y b si cambió código.
e. Commit propio sin push en `wifi`, añadiendo los archivos por nombre (nunca `git add -A`), con
   `git -c user.name="AnyLink 360 local" -c user.email="local@localhost" commit` (no configurar
   identidad) y la línea `Co-Authored-By` que indique el sistema. Exportar a
   `docs\duet\wifi\wN_diff.patch` y resumir en `docs\HANDOFF_WIFI.md` (10 líneas como máximo, lo
   más reciente arriba). `HANDOFF_*.md` y los `.patch` quedan sin commit.

No tocar `update.txt` ni `third_party\XboxTLS\xboxtls_xbox.lib` (comprobar su SHA-256 antes y
después), ni lo ajeno sin commit. Sin `checkout`, `reset`, `clean` ni `stash`. Sin push, releases,
tags, PRs ni comentarios en GitHub.
