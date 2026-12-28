@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
setlocal
set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
call "%XEDK%\bin\win32\xdkvars.bat" >nul
set INCLUDE=%XEDK%\include\xbox;%XEDK%\include\xbox\sys
set LIB=%XEDK%\lib\xbox
cd /d "%ANYLINK_BUILD_ROOT%"

set BIN=%XEDK%\bin\win32
set OUT=tests\host\kbm_validation_20261223\full

if not exist "%OUT%" mkdir "%OUT%"
if not exist build mkdir build

echo === VARIANTE RGH/JTAG (UsbdSec=1) ===
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O2 /GF /Gm- /EHsc /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /D _MBCS /D ANYLINK_INCLUDE_USBDSEC=1 /Isrc /Isrc\ampjack\msvc_inc /Isrc\ampjack /Isrc\ampjack\core /Isrc\ampjack\micro-ecc /Isrc\ampjack\xbox360 /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo%OUT%\ /TP src\audio_capture.cpp src\audio_pipeline.cpp src\ble_gatt.cpp src\ble_hogp.cpp src\ble_link.cpp src\bt_chipset_db.cpp src\bt_hci_transport.cpp src\bt_hfp.cpp src\bt_hid.cpp src\bt_stack.cpp src\config_store.cpp src\compat.cpp src\hid_parse.cpp src\usb_filter.cpp src\kbm_map.cpp src\lang.cpp src\logger.cpp src\main.cpp src\guide_panel.cpp src\remap.cpp src\sbc_encoder.cpp src\usb_bt_detector.cpp src\usb_bt_driver.cpp src\usb_hci_core.cpp src\firmware_store.cpp src\dongle_ini.cpp src\bt_chipset.cpp src\bt_chipset_realtek.cpp src\bt_chipset_broadcom.cpp src\bt_chipset_generic_quirks.cpp src\bt_chipset_intel.cpp src\bt_chipset_mediatek.cpp src\usb_audio.cpp src\usb_hid.cpp src\xinput_virtual.cpp src\xbox_hooks.cpp src\title_gate.cpp src\ampjack_bridge.cpp src\usb_enet\usb_enet_compat.cpp src\usb_enet_hooks.cpp src\usb_enet_bridge.cpp src\usb_enet\CNicBase.cpp src\usb_enet\CUsbEnet.cpp src\usb_enet\UsbEnet.cpp src\usb_enet\UsbEnetChipset.cpp src\usb_enet\Ax88178.cpp src\usb_enet\Ax88179x_178A_772D.cpp src\usb_enet\Rtl8153.cpp src\usb_enet\Utils\Utilities.cpp
if errorlevel 1 goto fail

echo === AmpJack GIP / MT76 / DSP / HUD / TeamVoice ===
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O1 /GF /Gm- /EHsc /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /D _MBCS /D ANYLINK_INCLUDE_USBDSEC=1 /Isrc /Isrc\ampjack\msvc_inc /Isrc\ampjack /Isrc\ampjack\core /Isrc\ampjack\micro-ecc /Isrc\ampjack\xbox360 /FIaj_msvc_compat.h /Fo%OUT%\ /TP src\ampjack\core\dongle.c src\ampjack\core\gip.c src\ampjack\core\mt76.c src\ampjack\core\sha256.c src\ampjack\micro-ecc\uECC.c src\ampjack\xbox360\eq_360.c src\ampjack\xbox360\file_360.c src\ampjack\xbox360\game_360.c src\ampjack\xbox360\hud_360.c src\ampjack\xbox360\hud_panel.c src\ampjack\xbox360\micdsp_360.c src\ampjack\xbox360\mictest_360.c src\ampjack\xbox360\panel_360.c src\ampjack\xbox360\platform_360.c src\ampjack\xbox360\rumble_360.c src\ampjack\xbox360\settings_360.c src\ampjack\xbox360\side_360.c src\ampjack\xbox360\surround_360.c src\ampjack\xbox360\team_360.c src\ampjack\xbox360\voice_360.c src\ampjack\xbox360\xa_plugin.c src\ampjack\xbox360\xw_plugin.c
if errorlevel 1 goto fail

echo === Link ===
"%BIN%\link.exe" /DLL /XEX:NO /ALIGN:128,4096 /DEF:AnyLink360.def /ENTRY:_DllMainCRTStartup /OUT:"%OUT%\AnyLink360.dll" /OPT:REF /OPT:ICF /ignore:4089 xapilib.lib xboxkrnl.lib "%OUT%\*.obj"
if errorlevel 1 goto fail


echo BUILD_LINK_OK
exit /b 0
:fail
echo BUILD_LINK_FAIL
exit /b 1
