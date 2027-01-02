@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
setlocal
set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
call "%XEDK%\bin\win32\xdkvars.bat" >nul
set INCLUDE=%XEDK%\include\xbox;%XEDK%\include\xbox\sys
set LIB=%XEDK%\lib\xbox
cd /d "%~dp0"

set BIN=%XEDK%\bin\win32
set OUT=Release

if not exist "%OUT%" mkdir "%OUT%"
del /q "%OUT%\*.obj" >nul 2>&1
if not exist build mkdir build
copy /Y "build_config\anylink.xex.xml" "build\anylink.xex.xml" >nul
if errorlevel 1 goto fail

if not defined ANYLINK_WIFI_AIC set ANYLINK_WIFI_AIC=1
echo === VARIANTE PEER PRESSURE / PPLOADER (RGH config + experimento) ===
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O2 /GF /Gm- /EHsc /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /D _MBCS /D ANYLINK_WIFI_AIC=%ANYLINK_WIFI_AIC% /D ANYLINK_INCLUDE_USBDSEC=1 /D ANYLINK_PEERPRESSURE=1 /Isrc /Isrc\ampjack\msvc_inc /Isrc\ampjack /Isrc\ampjack\core /Isrc\ampjack\micro-ecc /Isrc\ampjack\xbox360 /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo%OUT%\ /TP src\audio_capture.cpp src\audio_pipeline.cpp src\bt_hci_transport.cpp src\bt_stack.cpp src\sbc_encoder.cpp src\usb_hci_core.cpp src\usb_audio.cpp src\wifi\wifi_crypto.cpp src\wifi\net_bridge_core.cpp src\wifi\net_bridge.cpp src\xinput_virtual.cpp src\usb_enet\usb_enet_compat.cpp src\usb_enet\CNicBase.cpp src\usb_enet\CUsbEnet.cpp src\usb_enet\UsbEnet.cpp src\usb_enet\UsbEnetChipset.cpp src\usb_enet\Rtl8153.cpp src\usb_enet\Utils\Utilities.cpp
if errorlevel 1 goto fail

echo === Wi-Fi: nucleo, AIC, Realtek (rtw88) y MediaTek (mt76) ===
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O1 /GF /Gm- /EHsc /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /D _MBCS /D ANYLINK_WIFI_AIC=%ANYLINK_WIFI_AIC% /D ANYLINK_INCLUDE_USBDSEC=1 /D ANYLINK_PEERPRESSURE=1 /Isrc /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo%OUT%\ /TP src\pad_modes.cpp src\pad_map.cpp src\pad_map_parse.cpp src\title_profile.cpp src\title_profile_parse.cpp src\config_store.cpp src\clock_sync.cpp src\device_report.cpp src\firmware_store.cpp src\health.cpp src\lang.cpp src\title_gate.cpp src\usb_filter.cpp src\compat.cpp src\dongle_ini.cpp src\safe_boot.cpp src\update_guard.cpp src\bt_chipset.cpp src\bt_chipset_db.cpp src\bt_chipset_realtek.cpp src\bt_chipset_broadcom.cpp src\bt_chipset_generic_quirks.cpp src\bt_chipset_intel.cpp src\bt_chipset_mediatek.cpp src\bt_chipset_aic.cpp src\kbm_map.cpp src\periph.cpp src\remap.cpp src\hid_parse.cpp src\usb_bt_detector.cpp src\ble_gatt.cpp src\ble_hogp.cpp src\ble_link.cpp src\bt_hid.cpp src\usb_hid.cpp src\logger.cpp src\wifi\wifi_regdom.cpp src\wifi\wifi_frame.cpp src\wifi\wifi_supplicant.cpp src\wifi\wifi_core.cpp src\wifi\wifi_ini.cpp src\wifi\wifi_link.cpp src\wifi\wifi_sae.cpp src\wifi\wifi_selector.cpp src\wifi\wifi_store.cpp src\wifi\wifi_thread.cpp src\wifi\wifi_sys_thread.cpp src\wifi\net_loopback.cpp src\wifi\usb_modeswitch.cpp src\wifi\usb_combo_owner.cpp src\wifi\aic8800\aic_fw_loader.cpp src\wifi\aic8800\aic_usb_boot.cpp src\wifi\aic8800\aic_wifi.cpp src\wifi\aic8800\aic_wifi_usb.cpp src\wifi\rtw88\rtw8812a.cpp src\wifi\rtw88\rtw8812a_table.cpp src\wifi\rtw88\rtw8821a.cpp src\wifi\rtw88\rtw8821a_table.cpp src\wifi\rtw88\rtw8821c.cpp src\wifi\rtw88\rtw8822b.cpp src\wifi\rtw88\rtw8822c.cpp src\wifi\rtw88\rtw88xxa.cpp src\wifi\rtw88\rtw_coex.cpp src\wifi\rtw88\rtw_efuse.cpp src\wifi\rtw88\rtw_fw.cpp src\wifi\rtw88\rtw_hci.cpp src\wifi\rtw88\rtw_mac.cpp src\wifi\rtw88\rtw_main.cpp src\wifi\rtw88\rtw_phy.cpp src\wifi\rtw88\rtw_port.cpp src\wifi\rtw88\rtw_regd.cpp src\wifi\rtw88\rtw_rx.cpp src\wifi\rtw88\rtw_sec.cpp src\wifi\rtw88\rtw_sta.cpp src\wifi\rtw88\rtw_table_refs.cpp src\wifi\rtw88\rtw_tables.cpp src\wifi\rtw88\rtw_tx.cpp src\wifi\rtw88\rtw_usb.cpp src\wifi\rtw88\rtw_util.cpp src\wifi\rtw88\rtw_wifi.cpp src\wifi\rtw88\rtw_wifi_usb.cpp src\wifi\mt76\mt76_io.cpp src\wifi\mt76\mt76x2_init.cpp src\wifi\mt76\mt76x2_mac.cpp src\wifi\mt76\mt76x2_phy.cpp src\wifi\mt76\mt7921_mac.cpp src\wifi\mt76\mt7921_mcu.cpp src\wifi\mt76\mt_wifi.cpp src\wifi\mt76\mt_wifi_usb.cpp src\wifi\wifi_usb_port.cpp src\wifi\usb_tether_proto.cpp src\wifi\usb_tether.cpp src\new_device.cpp src\bt_link_ctl.cpp
if errorlevel 1 goto fail

echo === Cold UI/Bridge (/O1) ===
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O1 /GF /Gm- /EHsc /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /D _MBCS /D ANYLINK_WIFI_AIC=%ANYLINK_WIFI_AIC% /D ANYLINK_INCLUDE_USBDSEC=1 /D ANYLINK_PEERPRESSURE=1 /Isrc /Isrc\ampjack\msvc_inc /Isrc\ampjack /Isrc\ampjack\core /Isrc\ampjack\micro-ecc /Isrc\ampjack\xbox360 /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo%OUT%\ /TP src\usb_bt_driver.cpp src\mousehook\mousehook_directaim.cpp src\nic_arbiter.cpp src\bt_hfp.cpp src\usb_enet_hooks.cpp src\guide_panel.cpp src\guide_tabs.cpp src\usb_enet_bridge.cpp src\main.cpp src\mousehook\camera_learn.cpp src\mousehook\camera_known.cpp src\xbox_hooks.cpp src\ampjack_bridge.cpp src\usb_enet\Ax88178.cpp src\usb_enet\Ax88179x_178A_772D.cpp
if errorlevel 1 goto fail

echo === AmpJack GIP / MT76 / DSP / HUD / TeamVoice ===
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O1 /GF /Gm- /EHsc /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /D _MBCS /D ANYLINK_INCLUDE_USBDSEC=1 /D ANYLINK_PEERPRESSURE=1 /Isrc /Isrc\ampjack\msvc_inc /Isrc\ampjack /Isrc\ampjack\core /Isrc\ampjack\micro-ecc /Isrc\ampjack\xbox360 /FIaj_msvc_compat.h /Fo%OUT%\ /TP src\ampjack\core\dongle.c src\ampjack\core\gip.c src\ampjack\core\mt76.c src\ampjack\core\sha256.c src\ampjack\micro-ecc\uECC.c src\wifi\wifi_p256.cpp src\ampjack\xbox360\eq_360.c src\ampjack\xbox360\file_360.c src\ampjack\xbox360\game_360.c src\ampjack\xbox360\hud_360.c src\ampjack\xbox360\hud_panel.c src\ampjack\xbox360\micdsp_360.c src\ampjack\xbox360\mictest_360.c src\ampjack\xbox360\panel_360.c src\ampjack\xbox360\platform_360.c src\ampjack\xbox360\rumble_360.c src\ampjack\xbox360\settings_360.c src\ampjack\xbox360\side_360.c src\ampjack\xbox360\surround_360.c src\ampjack\xbox360\team_360.c src\ampjack\xbox360\voice_360.c src\ampjack\xbox360\xa_plugin.c src\ampjack\xbox360\xw_plugin.c
if errorlevel 1 goto fail

echo === Link ===
"%BIN%\link.exe" /DLL /XEX:NO /ALIGN:128,4096 /DEF:AnyLink360.def /ENTRY:_DllMainCRTStartup /PDBALTPATH:%%_PDB%% /OUT:"%OUT%\AnyLink360.dll" /OPT:REF /OPT:ICF /ignore:4089 xapilib.lib xboxkrnl.lib "%OUT%\*.obj"
if errorlevel 1 goto fail

echo === imagexex ===
"%BIN%\imagexex.exe" /nologo /config:"build\anylink.xex.xml" /out:"build\AnyLink360.xex" "%OUT%\AnyLink360.dll"
if errorlevel 1 goto fail

echo === xextool ===
"tools\xextool.exe" -m r -e d -c b -r a "build\AnyLink360.xex"
if errorlevel 1 goto fail

powershell -NoProfile -ExecutionPolicy Bypass -File scripts\check_image_size.ps1 "build\AnyLink360.xex"
if errorlevel 1 goto fail

copy /Y "build\AnyLink360.xex" "build\AnyLink360_PeerPressure.xex" >nul
copy /Y "%OUT%\AnyLink360.dll" "build\AnyLink360_PeerPressure.dll" >nul
echo BUILD_OK_PEERPRESSURE
exit /b 0
:fail
echo BUILD_FAIL
exit /b 1
