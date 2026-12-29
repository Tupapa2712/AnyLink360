@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
rem Pruebas host con MSVC. Resultado en build\host_msvc\resultado.txt
setlocal enabledelayedexpansion
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0..\.."
set R=%CD%
set OUT=%R%\build\host_msvc
if not exist "%OUT%" mkdir "%OUT%"
call :main >"%OUT%\resultado.txt" 2>&1
exit /b

:main
set CF=/nologo /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS /I "%R%" /I "%R%\src" /I "%R%\manager"
set SRC=src\audio_capture.cpp src\ble_gatt.cpp src\ble_hogp.cpp src\ble_link.cpp src\bt_chipset.cpp src\bt_chipset_broadcom.cpp src\bt_chipset_db.cpp src\bt_chipset_generic_quirks.cpp src\bt_chipset_intel.cpp src\bt_chipset_mediatek.cpp src\bt_chipset_realtek.cpp src\bt_hfp.cpp src\bt_hid.cpp src\bt_link_ctl.cpp src\bt_stack.cpp src\config_store.cpp src\device_report.cpp src\firmware_store.cpp src\hid_parse.cpp src\lang.cpp src\pad_map.cpp src\pad_map_parse.cpp src\pad_modes.cpp src\periph.cpp src\remap.cpp src\sbc_encoder.cpp src\title_profile.cpp src\title_profile_parse.cpp src\usb_filter.cpp src\usb_hci_core.cpp
rem Suplicante, nucleo y enlace del Wi-Fi: los comparten varias pruebas
set WSUPP=/DuECC_ENABLE_VLI_API=1 src\wifi\wifi_p256.cpp /Tpsrc\ampjack\core\sha256.c /Tpsrc\ampjack\micro-ecc\uECC.c src\wifi\wifi_crypto.cpp src\wifi\wifi_regdom.cpp src\wifi\wifi_frame.cpp src\wifi\wifi_supplicant.cpp
set WCORE=%WSUPP% src\wifi\wifi_sae.cpp src\wifi\wifi_core.cpp
set WLINK=src\wifi\wifi_ini.cpp src\wifi\wifi_link.cpp %WCORE%
if not exist "%OUT%\common" mkdir "%OUT%\common"
cl %CF% /c /Fo"%OUT%\common\\" %SRC% >"%OUT%\common.log"
if errorlevel 1 (echo FAIL common & type "%OUT%\common.log" & exit /b 1)
cl %CF% /FIwindows.h /c /Fo"%OUT%\common\\" src\dongle_ini.cpp >>"%OUT%\common.log"
if errorlevel 1 (echo FAIL dongle_ini & type "%OUT%\common.log" & exit /b 1)
lib /nologo /OUT:"%OUT%\common.lib" "%OUT%\common\*.obj" >nul

call :t test_guitar_mode
call :t test_stability
call :t test_v5_fixes
call :t usb_enet_test
call :t test_time_layout
call :t test_switch_pro_timing
call :t test_issue38
call :t test_wii_remote
call :t test_kbm_mouse src\kbm_map.cpp
call :t test_kbm_manager_i18n manager\i18n.cpp
call :t test_cloud_exit_policy
call :t test_cloud_session
call :t test_mousehook_directaim "src\mousehook\camera_learn.cpp src\mousehook\camera_known.cpp src\kbm_map.cpp"
call :t test_pploader_ini
call :t test_guide_scene_filter
call :t test_manager_i18n_complete "manager\i18n.cpp manager\ui_msg.cpp"
call :t test_ui_sound
call :t test_language_setting manager\i18n.cpp
call :t test_config_53
call :t test_hud_language
call :t test_ble_link_maint
call :t test_sys_mem
call :t test_diag_report
call :t test_usbd_cfglen
call :t test_manager_update_check
call :t test_firmware_paths
call :t test_input_probe
call :t test_periph
call :t test_manager_install
call :t test_plugin_slots
call :t test_report third_party\qrcodegen\qrcodegen.c
call :t test_gip_guitar "/Tpsrc\ampjack\core\sha256.c /Tpsrc\ampjack\micro-ecc\uECC.c"
call :t test_wifi_device_db
call :t test_usb_modeswitch src\wifi\usb_modeswitch.cpp
call :t test_usb_combo_owner "src\wifi\usb_combo_owner.cpp src\wifi\usb_modeswitch.cpp"
call :t test_bt_chipset_aic "/DANYLINK_WIFI_AIC=1 src\bt_chipset.cpp src\bt_chipset_aic.cpp src\wifi\usb_combo_owner.cpp src\wifi\aic8800\aic_fw_loader.cpp src\wifi\aic8800\aic_usb_boot.cpp"
call :t test_wifi_crypto src\wifi\wifi_crypto.cpp
call :t test_wifi_wpa2 "%WSUPP%"
call :t test_wifi_core "%WCORE%"
call :t test_usb_tether src\wifi\usb_tether_proto.cpp
call :t test_new_device "src\new_device.cpp src\wifi\usb_combo_owner.cpp"
call :t test_net_bridge "src\wifi\usb_tether_proto.cpp src\wifi\net_bridge_core.cpp src\wifi\net_loopback.cpp %WCORE%"
call :t test_wifi_aic8800 "/DANYLINK_WIFI_AIC=1 manager\i18n.cpp src\bt_chipset.cpp src\bt_chipset_aic.cpp src\wifi\usb_combo_owner.cpp src\wifi\aic8800\aic_fw_loader.cpp src\wifi\aic8800\aic_usb_boot.cpp src\wifi\aic8800\aic_wifi.cpp %WLINK%"
call :t test_wifi_rtw88 "src\wifi\rtw88\*.cpp %WLINK%"
call :t test_wifi_mt76 "src\wifi\mt76\mt76_io.cpp src\wifi\mt76\mt7921_mcu.cpp src\wifi\mt76\mt7921_mac.cpp src\wifi\mt76\mt76x2_init.cpp src\wifi\mt76\mt76x2_phy.cpp src\wifi\mt76\mt76x2_mac.cpp src\wifi\mt76\mt_wifi.cpp %WLINK%"
call :t test_wifi_sae "%WCORE%"
call :t test_wifi_ini "src\wifi\wifi_ini.cpp src\wifi\wifi_crypto.cpp"
call :t test_manager_wifi "manager\wifi_text.cpp manager\i18n.cpp"
call :t test_wifi_selector "%WLINK% src\wifi\wifi_selector.cpp src\wifi\wifi_store.cpp"
call :t test_manager_fw_copy
rem Estabilidad en sesiones largas (X12a)
call :t test_acl_credits
call :t test_bt_link_ctl
call :t test_guide_tabs
call :t test_dev_restart
call :t test_bt_rx_path
call :t test_usbd_call_ring
call :t test_log_core
call :t test_health
call :t test_dpc_paths
rem Adaptadores dobles y cargadores Bluetooth (X12b)
call :t test_bt_loaders src\wifi\usb_combo_owner.cpp
call :t test_combo_hold
rem Vibracion (X14)
call :t test_rumble_policy
call :t test_rumble_proto
call :t test_rumble_radio
call :t test_gip_start "/Tpsrc\ampjack\core\sha256.c /Tpsrc\ampjack\micro-ecc\uECC.c"
rem Variantes, arranque seguro y plugins (X12c)
call :t test_safe_boot
call :t test_kernel_patch
call :t test_plugin_table
call :t test_boot_undo
call :t test_enet_user_control
call :t test_aj_usb_io "/Isrc\ampjack\msvc_inc /Isrc\ampjack"
call :t test_xone_fixes "/Isrc\ampjack\msvc_inc /Isrc\ampjack"
call :t test_bt_handshake
call :t test_bt_remove
call :t test_pad_snapshot
call :t test_pad_layouts
call :t test_pool_tables
rem Memoria segun lo conectado (X7M)
call :t test_mem_cycles "/Itests\host\fake360"
call :t test_mem_tables "/Itests\host\fake360 /DANYLINK_WIFI_AIC=1"
call :t test_lang_texts
call :t test_chinese manager\i18n.cpp
call :t test_image_size
rem Wii, GameCube, emuladores y mapeo (X13)
call :t test_wii_gc
call :t test_pad_modes
call :t test_pad_map
call :t test_pad_regression
rem Probador, asistente de mapeo y dibujos de mandos (X2)
call :t test_manager_mapping "manager\pad_cfg.cpp manager\pad_wizard.cpp"
call :t test_mapping_store manager\pad_cfg.cpp
call :t test_pad_art "/Itests\host\xdk_stub manager\pad_art.cpp manager\pad_view.cpp manager\renderer.cpp manager\stb_image_impl.cpp"
call :t test_pad_screen "/DPADSCREEN_TEST /DSCREEN_PROBE /Itests\host\xdk_stub manager\pad_art.cpp manager\pad_view.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\i18n.cpp manager\compact_ui.cpp manager\renderer.cpp manager\stb_image_impl.cpp"
rem Asistentes de emparejar y de Wi-Fi (X5)
call :t test_wizard_bt "/DPADSCREEN_TEST /DSCREEN_PROBE /Itests\host\xdk_stub manager\wizard_bt.cpp manager\pad_art.cpp manager\pad_view.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\wizard_ui.cpp manager\i18n.cpp manager\compact_ui.cpp manager\renderer.cpp manager\stb_image_impl.cpp"
call :t test_tether_screen "/DPADSCREEN_TEST /DSCREEN_PROBE /Itests\host\xdk_stub manager\wifi_text.cpp manager\pad_art.cpp manager\pad_view.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\i18n.cpp manager\compact_ui.cpp manager\renderer.cpp manager\stb_image_impl.cpp"
call :t test_cloud_screen "/DPADSCREEN_TEST /DSCREEN_PROBE /Itests\host\xdk_stub manager\cloud_screen.cpp manager\wizard_ui.cpp manager\pad_art.cpp manager\pad_view.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\i18n.cpp manager\compact_ui.cpp manager\renderer.cpp manager\stb_image_impl.cpp"
call :t test_device_screen "/DPADSCREEN_TEST /DSCREEN_PROBE /Itests\host\xdk_stub manager\device_screen.cpp manager\wizard_ui.cpp manager\pad_art.cpp manager\pad_view.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\i18n.cpp manager\compact_ui.cpp manager\renderer.cpp manager\stb_image_impl.cpp"
call :t test_plugin_screen "/DPADSCREEN_TEST /DSCREEN_PROBE /Itests\host\xdk_stub manager\plugin_screen.cpp manager\wizard_ui.cpp manager\pad_art.cpp manager\pad_view.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\i18n.cpp manager\compact_ui.cpp manager\renderer.cpp manager\stb_image_impl.cpp"
call :t test_wizard_wifi "/DPADSCREEN_TEST /DSCREEN_PROBE /Itests\host\xdk_stub manager\wizard_wifi.cpp manager\wifi_text.cpp manager\pad_art.cpp manager\pad_view.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\wizard_ui.cpp manager\i18n.cpp manager\compact_ui.cpp manager\renderer.cpp manager\stb_image_impl.cpp"
rem Respaldo de la configuracion (X6), con el cifrado real de BearSSL
set BSSL=/Ithird_party\XboxTLS\SSL third_party\XboxTLS\SSL\aead\gcm.c third_party\XboxTLS\SSL\hash\ghash_ctmul.c third_party\XboxTLS\SSL\hash\sha2small.c third_party\XboxTLS\SSL\mac\hmac.c third_party\XboxTLS\SSL\symcipher\aes_ct.c third_party\XboxTLS\SSL\symcipher\aes_ct_enc.c third_party\XboxTLS\SSL\symcipher\aes_ct_ctr.c third_party\XboxTLS\SSL\codec\dec32be.c third_party\XboxTLS\SSL\codec\enc32be.c third_party\XboxTLS\SSL\codec\dec32le.c third_party\XboxTLS\SSL\codec\enc32le.c
set BKUP=manager\backup_crypto.cpp manager\backup_format.cpp manager\backup_data.cpp manager\backup_job.cpp src\wifi\wifi_ini.cpp src\wifi\wifi_crypto.cpp
call :t test_backup_screen "/DPADSCREEN_TEST /DSCREEN_PROBE /Itests\host\xdk_stub manager\backup_screen.cpp %BKUP% src\mousehook\camera_learn.cpp manager\wifi_text.cpp manager\pad_art.cpp manager\pad_view.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\wizard_ui.cpp manager\i18n.cpp manager\compact_ui.cpp manager\renderer.cpp manager\stb_image_impl.cpp %BSSL%"
call :t test_backup "%BKUP% src\mousehook\camera_learn.cpp %BSSL%"
rem Todas las pantallas del Manager: 7 modos de video, dos tamanos de texto y 7 idiomas (X9C)
call :t test_manager_screens "/O2 /EHa /DPADSCREEN_TEST /DOSK_TEST /DXDK_APP /DSCREEN_PROBE /DGetTickCount=FakeTickCount /Itests\host /Itests\host\xdk_stub /Ithird_party\XboxTLS manager\backup_screen.cpp manager\cloud_screen.cpp manager\device_screen.cpp manager\plugin_screen.cpp manager\ipc_client.cpp manager\osk.cpp manager\osk_view.cpp manager\pad_art.cpp manager\pad_view.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\profile_cfg.cpp manager\profile_screen.cpp manager\ui_msg.cpp manager\wifi_text.cpp manager\wizard_bt.cpp manager\wizard_ui.cpp manager\wizard_wifi.cpp manager\compact_ui.cpp manager\i18n.cpp manager\renderer.cpp manager\stb_image_impl.cpp src\mousehook\camera_learn.cpp third_party\qrcodegen\qrcodegen.c %BKUP% %BSSL% /link user32.lib"
rem Teclado en pantalla (X3)
call :t test_osk "/DOSK_TEST /Itests\host\xdk_stub manager\osk.cpp manager\osk_view.cpp manager\i18n.cpp manager\renderer.cpp manager\stb_image_impl.cpp"
rem Perfiles por juego (X4)
call :t test_profiles "src\kbm_map.cpp src\title_gate.cpp"
call :t test_profile_screen "/DPADSCREEN_TEST /DSCREEN_PROBE /Itests\host\xdk_stub src\kbm_map.cpp manager\pad_art.cpp manager\pad_view.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\profile_cfg.cpp manager\profile_screen.cpp manager\i18n.cpp manager\compact_ui.cpp manager\renderer.cpp manager\stb_image_impl.cpp"
rem Actualizador por conjunto (X1)
call :t test_hack_detect
call :t test_variant_select
call :t test_manager_semver
call :t test_manager_update_verify "/Tcsrc\ampjack\core\sha256.c /Tcsrc\ampjack\micro-ecc\uECC.c"
call :t test_manager_rollback /Tcsrc\ampjack\core\sha256.c
call :t test_set_release "/Tcsrc\ampjack\core\sha256.c /Tcsrc\ampjack\micro-ecc\uECC.c"
call :t test_bearssl_cbc "/Ithird_party\XboxTLS\SSL\inc /Ithird_party\XboxTLS\SSL third_party\XboxTLS\SSL\ssl\ssl_rec_cbc.c"
powershell -NoProfile -ExecutionPolicy Bypass -File tests\host\test_fw_pack_aic.ps1 >"%OUT%\test_fw_pack_aic.run.log" 2>&1
echo test_fw_pack_aic exit=%errorlevel%
type "%OUT%\test_fw_pack_aic.run.log"
echo FIN
exit /b 0

:t
if not exist "%OUT%\%1" mkdir "%OUT%\%1"
cl %CF% /Fo"%OUT%\%1\\" /Fe"%OUT%\%1\%1.exe" tests\host\%1.cpp %~2 "%OUT%\common.lib" >"%OUT%\%1.build.log"
if errorlevel 1 (echo BUILD_FAIL %1 & findstr /C:"error" "%OUT%\%1.build.log" & exit /b 0)
set RUNDIR=%R%
if "%1"=="test_v5_fixes" set RUNDIR=%R%\tests\host
pushd "!RUNDIR!"
"%OUT%\%1\%1.exe" "%OUT%\%1" >"%OUT%\%1.run.log" 2>&1
echo %1 exit=!errorlevel!
type "%OUT%\%1.run.log"
popd
exit /b 0
