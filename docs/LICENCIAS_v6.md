# Licencias de AnyLink 360 v6.0

Revisión del 25/12/2026. No es asesoramiento legal. el autor ha decidido **GPL-3.0-or-later** para el
código propio: `LICENSE` en la raíz, autores en `CREDITS.md` y cabecera SPDX en los archivos propios.
No se ha cambiado la licencia de ningún componente de terceros.

Sin cabecera SPDX nueva, a propósito: `src/ampjack`, `src/usb_enet`, `third_party`, los archivos
adaptados de CUsbEnet (`src/usb_enet.h`, `usb_enet_bridge.cpp`, `usb_enet_hooks.cpp/.h`,
`usb_enet_logic.h`), los portados de X360Remap (`camera_known.cpp`, `camera_learn.cpp/.h`,
`mousehook_directaim.cpp/.h`), `manager/stb_image.h` y los archivos de datos generados.

## ⚠ Conflicto: GPL-2.0-only enlazado con GPL-3.0 en el mismo `.xex`

`src/usb_enet` viene de [CUsbEnet](https://github.com/proferabg/CUsbEnet) (vía
[NetUsb360](https://github.com/marcusisdahl/NetUsb360)). Los dos README dicen literalmente
**"GNU General Public License, version 2 only (`GPL-2.0-only`)"**, sin "or later". En el árbol,
`Rtl8153.cpp/.h` llevan `SPDX-License-Identifier: GPL-2.0-only`; el resto de la carpeta no tiene
cabecera y queda bajo la licencia del proyecto de origen.

Cada variante del plugin enlaza ese código con AmpJack (GPL-3.0-or-later), el mousehook de
X360Remap (GPL-3.0) y estructuras de hiddriver360 (GPL-3.0). **GPL-2.0-only y GPL-3.0 no son
compatibles**: ese `.xex` combinado no se puede distribuir cumpliendo ambas. Además, la tabla HRTF
de SADIE II (Apache-2.0) tampoco es compatible con GPL-2.0.

Esto ya afecta a la release pública 5.3.0, que incluye USB Ethernet y AmpJack.

**Pendiente, sin resolver:** su licencia no se ha tocado. Hace falta que sus autores lo pasen a
`GPL-2.0-or-later` o reescribirlo. Salidas posibles (decide el autor):

1. Pedir a proferabg (y a marcusisdahl por sus cambios) que relicencien como `GPL-2.0-or-later`,
   o que den una excepción escrita.
2. Sacar USB Ethernet a un plugin aparte (su propio `.xex` GPL-2.0-only, sin enlazar con el resto).
3. Distribuir sin USB Ethernet.
4. Sustituirlo por una implementación propia con licencia compatible.

Nota: CUsbEnet declara que se desarrolló con referencia a drivers GPL-2.0 de Linux (`r8152`), así
que la relicencia podría no depender solo de sus autores.

W4 no cambia esto: `usb_enet_hooks.cpp/.h` y `usb_enet_bridge.cpp` siguen siendo GPL-2.0-only y ahora llaman
a `src/nic_arbiter.*` (GPL-3.0-or-later), que es una mezcla más del mismo tipo. El puente Wi-Fi no depende de
ellos, así que quitar USB Ethernet (salidas 2 y 3) no lo afecta.

## ⚠ Firmware Broadcom: parece no redistribuible

Los tres `.hcd` (`BCM20702A1-0a5c-21e6`, `BCM20702A1-0a5c-21e8`, `BCM43142A0-0a5c-21d7`) son
idénticos byte a byte a los de [winterheart/broadcom-bt-firmware](https://github.com/winterheart/broadcom-bt-firmware).
El acuerdo publicado allí (EULA WIDCOMM/Broadcom) es personal, no transferible y solo permite una
copia de respaldo. No se han quitado del paquete: decide el autor.

## Componentes

| Componente | Carpeta | Licencia | Fuente comprobada |
|---|---|---|---|
| Mousehook / direct aim (X360Remap, HB-Agadir), incl. líneas de cámara y la de Rogue Warrior | `src/mousehook` | GPL-3.0 (el README no dice "only" ni "or later") | `LICENSE` y `NOTICE_X360REMAPP.txt` de la carpeta; repo HB-Agadir/x360remap |
| Datos de cámara importados de Xenia / Xenia Canary Mousehook | `src/mousehook/camera_known.cpp` | BSD-3-Clause | `LICENSE` de xenia-canary/xenia-canary; comentario del propio archivo |
| AmpJack (Roasted-Codes) | `src/ampjack` | GPL-3.0-or-later | `NOTICE`, `LICENSE`, cabeceras SPDX |
| Partes portadas de xone (S. von Wnuck-Lipinski) | `src/ampjack/core` | GPL-2.0-or-later | cabecera SPDX de `bus/protocol.c` en dlundqvist/xone |
| micro-ecc (K. MacKay) | `src/ampjack/micro-ecc` | BSD-2-Clause | `LICENSE.txt` |
| Datos HRTF SADIE II (Univ. de York) | `src/ampjack/xbox360/surround_tab.h` | Apache-2.0 | `src/ampjack/NOTICE` |
| Presets ZEFERENCE (ZaliaS) | `xw.presets` | **sin licencia en el origen**; solo consta "the owner of this project has cleared bundling them" (dueño de AmpJack) | `src/ampjack/PRESETS_CREDITS.txt` |
| Estructuras de hiddriver360 (EinTim23) | `src/ampjack/xbox360/usbd.h` | GPL-3.0 | cabecera del archivo; repo EinTim23/hiddriver360 |
| CUsbEnet (proferabg) / NetUsb360 (marcusisdahl) | `src/usb_enet` | **GPL-2.0-only** (algunas cabeceras, `GPL-2.0-or-later`) | README de ambos repos; SPDX en `Rtl8153.*` |
| Hechos del kernel de red 17559 (de CUsbEnet y NetUsb360) | `docs/wifi/NET_BRIDGE.md`; con ellos se escribió `src/wifi/net_bridge*` y `src/nic_arbiter.*` | sin código copiado; el código nuevo es GPL-3.0-or-later | "Comprobación de licencia" en `docs/wifi/NET_BRIDGE.md` |
| xkelib | `src/usb_enet/xkelib` | MIT | `LICENSE` de la carpeta |
| UsbdSecPatch (InvoxiPlayGames) | `src/xbox_hooks.cpp` | MIT | `LICENSE.txt` del repo |
| XInputCapsPatch (dispew) | `src/xbox_hooks.cpp` | MIT | `LICENSE` del repo |
| pploader (proferabg) | sin código copiado (solo se edita su `.ini`) | MIT | `LICENSE` del repo |
| QR Code generator 1.8.0 (Project Nayuki) | `third_party/qrcodegen` | MIT | `LICENSE.txt` y cabecera de `qrcodegen.c` |
| XboxTLS (Jakob Rangel) | `third_party/XboxTLS` | MIT | `LICENSE` de la carpeta |
| BearSSL (Thomas Pornin) | `third_party/XboxTLS/SSL` | MIT | cabeceras de los archivos |
| stb_image (Sean Barrett) | `manager/stb_image.h` | dominio público o MIT (a elegir) | final del propio archivo |
| SDL: listas de VID:PID | `src/hid_device_class_policy.h` | zlib (solo hechos, sin código) | repo libsdl-org/SDL |
| SDL_GameControllerDB (mdqinc y colaboradores) | `pads.db`, convertida con `scripts/gen_pad_base.py` | zlib | `LICENSE` del repo; `third_party/licenses/Zlib-SDL_GameControllerDB.txt` |
| HarissaCube (kernel64): Title ID y controles por defecto | `src/pad_modes.cpp` | **GPL-2.0-only**: no compatible con GPL-3.0; solo hechos, sin código | `LICENSE` del repo |
| hid-wiimote (Linux) y WiiBrew: protocolo del Wii Remote | `src/wii_ext.h` | GPL-2.0-or-later y wiki; solo hechos, sin código | cabecera de `hid-wiimote-core.c` |
| RetroBat (repo `retrobat`, commit `fa66f6874a67`) | ninguno | `license.txt`: código propio LGPL v3 salvo que el original diga otra; el conjunto, CC BY-NC-SA 4.0 (no comercial). **No se usa nada suyo** | `license.txt` del repo, leído el 2026-12-26 |
| EmulationStation de RetroBat (repo `emulationstation`, commit `1554c079ca95`): nombres de las entradas y formato de `es_input.cfg` | `src/pad_map_parse.cpp`, `manager/pad_cfg.cpp` | MIT (Alec Lofquist, 2014). Solo hechos: nombres, atributos, orden y GUID. Sin código ni datos copiados | `LICENSE.md` del repo, leído el 2026-12-26 |
| SDL: VID:PID de mandos arcade | `manager/pad_art.cpp` | zlib (solo hechos) | `initial_arcadestick_devices`, repo libsdl-org/SDL |
| Dibujos de los mandos | `manager/pads/*.svg` y `manager/pad_art_data.h` | **propios**, GPL-3.0-or-later. Sin fotos, renders ni logotipos de marcas | cabecera de cada SVG |
| Imágenes para los dashboards | `aurora_assets/propuesta_v6`, `scripts/gen_dash_art.py`, `scripts/dash_asset.py` | **propias**, GPL-3.0-or-later. Sin logotipos de marcas | cabecera de los scripts |
| Letras Chakra Petch y Barlow | `tools/_art_src/fonts` (no viajan en el paquete; en las imágenes van dibujadas) | SIL OFL 1.1, sin nombre reservado | `OFL.txt` de la carpeta |
| Formato .asset de Aurora (jrobiche) | `scripts/dash_asset.py` | solo hechos, sin código | repo jrobiche/xbox360-aurora-developer-documentation |
| PlasticBand (TheNathannator): VID:PID, botones y reporte de guitarra de Xbox One | `src/hid_device_class_policy.h`, `src/gip_guitar_policy.h` | CC BY-SA 4.0 (documentación; solo hechos, sin texto copiado) | README de TheNathannator/PlasticBand |
| x360db (xenia-manager) y listas de compatibilidad de Xenia: TitleID | `src/gip_guitar_policy.h` | solo hechos (identificadores); su licencia no se ha revisado | `games.json`, commit 3a673638 |
| hostap / wpa_supplicant (Jouni Malinen y colaboradores) | `src/wifi/wifi_supplicant.cpp` y `src/wifi/wifi_sae.cpp` (código propio escrito con `rsn_supp/wpa.c` y `common/sae.c` como referencia); mensajes en `tests/host/wifi_vectors.h` y vectores en `tests/host/test_wifi_sae.cpp` | BSD-3-Clause | `README` del repo; `third_party/licenses/BSD-3-Clause-hostap.txt` |
| wireless-regdb | `src/wifi/wifi_regdb.h` (datos resumidos) | ISC | `LICENSE` del repo; aviso completo en la cabecera |
| Capturas de Wireshark, vectores CCMP de FreeBSD (Sam Leffler), ejemplo de hashcat | `tests/host/` (no viaja en los binarios) | GPL-2.0-or-later (proyecto; las capturas no llevan aviso propio); BSD-3-Clause o GPL-2.0; MIT | cabecera de `tests/host/wifi_vectors.h` |
| Guitarras Rock Band 4 (NinjaStyle82, PR #69) | `src/ampjack/core/gip.c`, `src/ampjack_bridge.cpp`, `src/xinput_virtual.cpp` | aportado a AnyLink 360: GPL-3.0-or-later | PR #69 |
| rtw88 (Realtek Corporation y colaboradores) | `src/wifi/rtw88`, `firmware/wifi/*_tables.bin` | BSD-3-Clause (elegida entre GPL-2.0 OR BSD-3-Clause) | SPDX de cada archivo portado; `docs/wifi/RTW88.md` |
| Firmware Wi-Fi Realtek | `firmware/wifi/rtw*_fw.bin` | propietaria redistribuible en binario sin modificar | `WHENCE` y `LICENCE.rtlwifi_firmware.txt` de linux-firmware |
| mt76 (Felix Fietkau, Lorenzo Bianconi, Stanislaw Gruszka, MediaTek Inc. y colaboradores) | `src/wifi/mt76` | BSD-3-Clause-Clear | SPDX de cada archivo portado; `docs/wifi/MT76.md` |
| btmtk (MediaTek Inc.) | `src/bt_chipset_mediatek.cpp` (código propio escrito con `btmtk.c` como referencia) | ISC | SPDX del archivo de Linux; aviso completo en `docs/THIRD_PARTY_NOTICES.txt` |
| btusb (Linux): VID:PID y versiones de clones CSR | `src/bt_chipset_mediatek.cpp`, `src/usb_hci_core.cpp`, `src/bt_chipset.cpp` | GPL-2.0-or-later (solo hechos, sin código) | cabecera de `drivers/bluetooth/btusb_main.c` |
| Firmware Wi-Fi MediaTek | `firmware/wifi/WIFI_*MT7961*.bin`, `firmware/wifi/mt7662u*.bin` | propietaria redistribuible, no bajo GPL | `WHENCE` y `LICENCE.mediatek` de linux-firmware |
| Firmware Bluetooth Realtek, Intel, MediaTek | `firmware/` | propietarias redistribuibles; la de MediaTek prohíbe ponerlo bajo la GPL | `WHENCE` y `LICENSES/` de linux-firmware |
| Firmware Bluetooth Broadcom (`.hcd`) | `firmware/` | EULA que **no concede redistribución** (ver arriba) | winterheart/broadcom-bt-firmware |
| Ideas de enlace BLE y QR (HG-ERIK) | reimplementadas | su fork **no tiene licencia**: no se puede copiar su código | repo HG-ERIK/Bluetooth-Only-AnyLink |
| Referencias: Blue360 (MIT en su parte), bt360 (sin licencia), xboxdrv, hid-nintendo, WiiBrew | — | sin código copiado según las notas del proyecto (no auditado línea a línea) | — |

Se enlaza además con bibliotecas del Xbox 360 SDK de Microsoft (`xapilib`, `xboxkrnl`, `d3d9`,
`xmcore`, `xaudio2`, `xnet`), que son propietarias. La GPL solo lo permite bajo la excepción de
"bibliotecas del sistema", discutible para un SDK; una excepción explícita en la licencia lo aclararía.

## Lo que falta para cumplir

Ya incluidos en el paquete (`third_party/licenses/`): Apache-2.0 (SADIE II) y las licencias de firmware.

- Resolver USB Ethernet y el firmware de Broadcom.
- Licencia de los presets ZEFERENCE.
- Oferta del código fuente correspondiente al publicar binarios GPL.
- Las descargas sueltas (`.xex`, `firmware.pack`, instalación desde el Manager por GitHub) no llevan
  los avisos; sí los llevan `payload.zip` (instalador) y el ZIP del Manager, en
  `Apps\AnyLink 360\licenses\`.

## AIC8800 (Wi-Fi): licencia sin aclarar

Fuente: https://github.com/radxa-pkg/aic8800. Su `debian/copyright` dice GPL-2 para `src/*`
(copyright Radxa) y GPL-3+ para el empaquetado; las cabeceras del driver llevan solo
"Copyright (C) AICSemi", sin SPDX, y `aic_btusb.c` un aviso GPL-2.0-or-later propio. Se trata como **sin aclarar**.
En W0 y W1 solo se usan VID:PID y hechos del cambio de modo (fuentes en `docs/wifi/ARQUITECTURA.md`).
En W2, la carga de firmware (`src/wifi/aic8800/` y `src/bt_chipset_aic.cpp`) es código propio escrito
leyendo `aic_load_fw` y `aic_btusb`: usa sus números de mensaje, direcciones, valores y orden, y no copia
su código. Como se ha escrito mirando esa fuente, **no es una sala limpia** y su situación depende también
de esa licencia; por eso va aislado, con cabecera de procedencia y solo con `ANYLINK_WIFI_AIC=1` (ver
`docs/REGLAS_WIFI.md`).
En W5, el driver Wi-Fi (`aic_wifi*` en `src/wifi/aic8800/`) es también código propio escrito leyendo
`aic8800_fdrv`: usa sus números de mensaje, la disposición de los campos, los formatos de trama, el orden de
puesta en marcha y sus valores de potencia y calibración. **Riesgo:** es más extenso que en W2 y tampoco es
sala limpia; si AICSemi reclamara, o si su código resultara GPL-2.0-only e incompatible con la GPL-3.0 de
AnyLink, habría que retirarlo. Aun así, compilar con `ANYLINK_WIFI_AIC=0` quita del binario el cargador, el
Bluetooth y el Wi-Fi de este chip sin tocar nada más. El firmware: ver el apartado siguiente. Antes de publicar
binarios con esa opción activa hay que decidir si se acepta.

## Firmware del AIC8800D80: en el paquete, licencia PENDIENTE

Decisión del autor (2026-12-25): los seis archivos van **incluidos en el paquete**. No entran en git:
el empaquetado los toma de `firmware\aic8800\` y comprueba `scripts\aic8800_fw.sha256`.

- Titular: AICSemi. Origen: radxa-pkg/aic8800, commit `d0b8883ce132d1d80b81ba1677a62ddf1f1d2cd9`,
  `src/USB/driver_fw/fw/aic8800D80/`.
- **La licencia de redistribución sigue sin aclarar.** No hay texto de licencia para estos binarios;
  `debian/copyright` dice GPL-2 para `src/*` (Radxa) y no se ofrece el código fuente del firmware, así
  que tampoco se puede dar por cumplida la GPL-2.
- **Pendiente del autor antes de publicar:** conseguir permiso de AICSemi, o sacar los seis archivos
  del paquete (y del pack de firmware de la release).

| Archivo | Bytes | SHA-256 |
|---|---|---|
| `fmacfw_8800d80_h_u02.bin` | 358640 | `c5c8c774dfae93aed71f8da7489e35159192135e4929591ea8a945b76deba6bd` |
| `fmacfw_8800d80_u02.bin` | 358072 | `23f2bed2ac0e8f7bda8f36df7defd30d9b928c97867f6f0f01f28d89dd78d670` |
| `fw_adid_8800d80_u02.bin` | 1708 | `a526cbd02fcdc495f049f3ad6b5933cb08cd984b16790c716a060d582fee1a56` |
| `fw_patch_8800d80_u02.bin` | 32700 | `f0e2f5bbc17bc327ca7f1574ff55370dfd863d931514347bb4abc18a74f6218f` |
| `fw_patch_8800d80_u02_ext0.bin` | 16136 | `ca738f5ea5aca6021c4f48b60ff35e835dfdaf072a8490e3ba8ba0a42440e3e5` |
| `fw_patch_table_8800d80_u02.bin` | 1384 | `9decb77435b7e9713e33e32da483d683b7329ed93b672b2d1b134031d7da5f67` |
| `fmacfw_8800d80_u02_mcu1.bin` | 327037 | `1ec680c2b63dcaa0e5d33c5fb6d1857d030f8145c05c385e243760388a61a0da` |
| `fw_patch_8800d80_u02_mcu1.bin` | 25300 | `3c5fa5bb678b835adbe42cfe0326074cf8aa5c6d3b93d16d2943b63ad4106b72` |
| `fw_patch_table_8800d80_u02_mcu1.bin` | 984 | `58c07eb4c79de6e6beff683686495dec152688f7de59816cfbe71a0c664ca7c8` |

Los tres `_mcu1` (27/12/2026) son para los chips con la MCU de revisión 1. Mismo titular y misma licencia sin
aclarar; salen de la rama `legacy-mcu1` de `shenmintao/aic8800d80`, commit `13c0c775`, que los tomó de Radxa `254d47e6`.

## Letras chinas

- Manager: Noto Sans SC, SIL OFL 1.1. Solo las letras usadas y las 3755 corrientes, como dibujos en `manager/manager_cjk.h`.
- Panel de la Guía: Boutique Bitmap 9x9 1.93. Su licencia permite usarla, copiarla y modificarla sin límite, y pide que lo
  derivado conserve esa misma licencia: vale para `src/ampjack/xbox360/hud_cjk.h`, no para el resto del código.
- Los textos de las dos están en `docs/THIRD_PARTY_NOTICES.txt`, que va en el paquete.

## Notas sobre la licencia elegida

**GPL-3.0-or-later** es lo que
exige AmpJack y admite el resto (MIT, BSD, zlib, Apache-2.0, GPL-2.0-or-later). Conviene añadir una
excepción para enlazar con las bibliotecas del XDK (hace falta el permiso de los demás autores GPL).
El repositorio público hoy no declara licencia, y Tupapa2712 no es el único titular: hay que
contar con Roasted-Codes.
