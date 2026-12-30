# Nada de la 5.3 se ha perdido en la 6.0

Comparación hecha el 27/12/2026 entre `Versión 5.3` (publicada) y la 6.0. Es una comparación de código y de pruebas en PC: **en consola no se ha probado nada**.

## Resumen

| Qué | 5.3 | 6.0 | Falta |
|---|---|---|---|
| Funciones IPC exportadas | 75 | 97 | Ninguna: mismo número y mismos parámetros |
| Claves de `config.ini` del plugin | 45 y las `saved_*` | las mismas y 32 más | Ninguna |
| Pantallas del Manager | 17 | 31 | Ninguna |
| Idiomas | 7 | 7 | Ninguno |
| Archivos de `firmware\` | — | — | Ninguno |
| Dispositivos con reglas propias (VID:PID) | 126 | 910 | Ninguno |
| Variantes del plugin | RGH/JTAG, XeUnshackle, Peer Pressure | las mismas | Ninguna |

## Dispositivos: comparación automática

El filtro USB y el decodificador de mandos de las dos versiones (`usb_filter.cpp` y `hid_parse.cpp`) se compilaron por separado y recibieron lo mismo: 54 fabricantes con sus 65.536 productos (3.538.944 parejas), 48 combinaciones de interfaz y ajustes en cada una y 120 informes al azar en las que tienen perfil. El resultado cambia en 27 parejas, todas a propósito:

| Dispositivo | Cambio | Por qué |
|---|---|---|
| Wii Remote `057E:0306` | Otros botones y Nunchuk | La 5.3 los leía mal (#63) |
| PowerA `20D6:576D` | Vibración con su formato de 8 bytes, en lugar del de DualShock 3 | #60. No consta que con la 5.3 llegara a vibrar |
| 18 mandos con cable para Switch (`0E6F`, `0F0D`, `20D6`) | Orden de botones | Usaban el orden de Android; ahora, el de la lista de SDL |
| ShanWan `2563:0575` | Orden de botones | #45 |
| 6 adaptadores raphnet de Wii (`289B`) | Ahora se aceptan | En la 5.3 no se reclamaban |

El programa de comparación queda en `build\x8a_dif` (no va en git).

## IPC

Los números del 1 al 75 no se han movido, así que un Manager de la 5.3 encuentra las mismas funciones:

1 GetVersion, 2 GetStatus, 3 StartScan, 4 StopScan, 5 ConnectDevice, 6 DisconnectDevice, 7 SetVolume, 8 SetMute, 9 StartTestTone440Hz, 10 SaveConfig, 11 ForgetSavedDevice, 12 ForgetDeviceByMac, 13 SetAudioProfileMode, 14 GetUsbAudioStatus, 15 SetAudioOutputMode, 16 SetUsbAudioVolume, 17 SetUsbAudioMute, 18 SetUsbChannelMode, 19 StartChannelTest, 20 GetHidStatus, 21 SetHidOptions, 22 GetConflictText, 23 SetRemap, 24 ResetRemap, 25 SaveRemap, 26 SetLanguage, 27 SetTheme, 28 DisconnectControllers, 29 FactoryReset, 30 SetRemapAxis, 31 SetSwapAB, 32 GetRemapExt, 33 SetManagerAdvanced, 34 SetKbmEnabled, 35 SetKbmSensitivity, 36 SetKbmDeadzone, 37 SetKbmInvertY, 38 SetKbmKey, 39 SetKbmMouse, 40 ResetKbm, 41 SetMicMonitor, 42 PrepareExit, 43 GetTitleExceptions, 44 GetSeenTitles, 45 SetTitleException, 46 RemoveTitleException, 47 GetCurrentTitleId, 48 SetGuideSuppress, 49 SetDs4Audio, 50 SetLsToDpad, 51 GetLsToDpad, 52 SetVibrationScale, 53 GetVibrationScale, 54 SetImpulseTriggers, 55 GetImpulseTriggers, 56 GetReleaseVersion, 57 GetBuildVariant, 58 GetPluginPath, 59 GetKbmProfiles, 60 SaveKbmProfile, 61 LoadKbmProfile, 62 DeleteKbmProfile, 63 SetKbmPreset, 64 SetKbmSensitivityY, 65 SetKbmSmoothing, 66 DuplicateKbmProfile, 67 SetMicControl, 68 DisconnectControllerMac, 69 GetWirelessStatus, 70 GetUsbEnetStatus, 71 SetUsbEthEnabled, 72 ReloadFirmware, 73 SetGuitarMode, 74 SetCloudGamingMode, 75 GetCloudGamingMode.

Nuevos: 76 SetKbmInvertX, 77 SetKbmMouseToStick, 78 SetCloudExitFixes, 79 GetCloudExitFixes, 80 SetKbmMousehook, 81 GetMousehookStatus, 82 DeviceReport, 83 SetMousehookOption, 84 Periph, 85 ConfigFlag, 86 GuitarOption, 87 WifiGet, 88 WifiInfo, 89 WifiList, 90 WifiDo, 91 SafeBoot, 92 PadMap, 93 GetEmuPads, 94 NewDevice, 95 Cloud, 96 BtDevice, 97 DevRestart.

## Pantallas del Manager

| 5.3 | 6.0 |
|---|---|
| Inicio, Bluetooth, Audio, Audio USB, Controles, Configuración | Igual, con más filas |
| Remapeo, Probador, Prueba analógica, Teclado y ratón | Igual; los dibujos de los mandos son nuevos (`pad_art`, `pad_draw`) |
| Diseños de mandos | Igual, sin las fotos: ahora se dibujan |
| Excepciones, Diagnóstico, Test de velocidad | Igual |
| Instalador, Actualizar, Firmware | Igual; el instalador ya no enseña la línea que avisaba de los archivos de Bluetooth, porque los instala él |

De los 255 textos que pintaba la 5.3 solo falta esa línea (`MT_INST_BT_FW`).

## Plugin

| Función de la 5.3 | En la 6.0 |
|---|---|
| Mandos USB, 2,4 GHz, Bluetooth, BLE, teclado y ratón | `usb_hid.cpp`, `bt_*.cpp`, `ble_*.cpp`, `kbm_map.cpp` |
| Mandos y auriculares de Xbox One/Series | `src\ampjack` |
| Audio Bluetooth y USB, 5.1 y 7.1 | `bt_audio.cpp`, `usb_audio.cpp` |
| Ethernet USB | `usb_enet_bridge.cpp`, `src\usb_enet` |
| Panel de la Guía | `guide_panel.cpp`. La barra de volumen a pantalla completa pasó a pestañas en X9B (`guide_tabs.*`), con los mismos ajustes |
| Modo Cloud | Igual, con la opción de un solo arranque |
| UsbdSecPatch, XInputCapsPatch, trampolines 855 y 421 | Igual, y con las mismas condiciones de kernel |
| `remap.ini`, `dongle.ini`, `xw.presets` y los demás archivos | Se leen igual |
| Firmware MediaTek por Bluetooth | El nombre del archivo sale del chip. La 5.3 probaba una lista a ciegas. MT7622 y MT7935 ya no se cargan solos: el primero no es USB y del segundo no hay archivo en el paquete. Se puede forzar en `dongle.ini` |
| `boot.lock` | Lo sustituye el arranque seguro (`safe_boot`). Si la 5.3 dejó uno, se borra |

## Ajustes

Prueba: `tests\host\test_config_53.cpp`, con el código real. Un `config.ini` de la 5.3 con todo cambiado, notas del usuario, claves de otros programas y dos dispositivos emparejados sale **línea a línea igual y en el mismo orden**; solo se añaden las claves nuevas. Una clave nueva que no esté en la tabla hace fallar la prueba.

Ningún valor por defecto de la 5.3 ha cambiado.

| Clave nueva | Sin `config.ini` y con el de 5.3 | Con texto sin sentido | Con `-1` o `99999` |
|---|---|---|---|
| `ble_keepalive`, `manager_update_check`, `profiles`, `reboot_close`, `cloud_exit_safe` | 1 | 1 | 1 |
| `bt_worker_event`, `hid_switch_minimal_init`, `usbd_cfglen_patch`, `wifi`, `usb_tether`, `a2dp_adaptive_bitpool`, `diag_net_loopback`, `cloud_test` | 0 | 0 | 0 |
| `profile_notice`, `cloud_exit_fix_*` (7 interruptores y `_all`) | 0 | 0 | 1 |
| `cloud_exit_fix_hold_ms` | 12000 | 12000 | 12000 / se limita a 60000 al usarlo |
| `usb_modeswitch` | 1 | 1 | 0 |
| `safe_boot` | 1 | 1 | 1 |
| `wifi_country`, `guitar_pickup`, `guitar_subtype` | auto | auto | auto |
| `net_prefer` | enet | enet | enet |
| `guitar_tilt_on` / `guitar_tilt_off` | 48 / 24 | 48 / 24 | 48 / 24 |
| `mem_guard_kb` | 512 (un 128 guardado por una versión anterior también) | 512 | 512 / 1024 |

Del Manager (el plugin solo las conserva): `ui_sounds` 1, `ui_volume` 60, `screen_aspect` auto, `text_size` normal, `keyboard` el de AnyLink, `dashboard`, `dashboard_path`, `exit_dashboard`, `hack_type` y `update_channel` automáticos. Un valor que no se entiende deja el de siempre.

Encendido por defecto que la 5.3 no tenía: mantener despiertos los mandos BLE, perfiles por juego (sin perfiles no hacen nada), arranque seguro automático, cierre de dispositivos antes de reiniciar desde el Manager, cambio de modo de los adaptadores Wi-Fi que arrancan como disco, aviso de actualizaciones y sonidos del Manager. Desde el 27/12, también los informes de más de 20 bytes de mandos de Xbox 360 por cable (solo kernel 17559), volver a ofrecer una vez lo que estaba puesto al encender y el inicio mínimo automático de `057E:2009` tras dos conexiones vacías.
