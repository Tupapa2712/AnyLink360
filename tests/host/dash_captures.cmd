@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
rem Pinta las capturas del Manager para los dashboards (dash_captures.cpp). No es una prueba.
rem Uso: tests\host\dash_captures.cmd carpeta_de_salida
rem Los archivos son los de test_manager_screens en run_host_tests_msvc.cmd.
setlocal
if "%~1"=="" exit /b 2
set "DEST=%~f1"
if not exist "%DEST%\obj" mkdir "%DEST%\obj"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0..\.."
set R=%CD%
set CF=/nologo /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS /I "%R%" /I "%R%\src" /I "%R%\manager"
set BSSL=/Ithird_party\XboxTLS\SSL third_party\XboxTLS\SSL\aead\gcm.c third_party\XboxTLS\SSL\hash\ghash_ctmul.c third_party\XboxTLS\SSL\hash\sha2small.c third_party\XboxTLS\SSL\mac\hmac.c third_party\XboxTLS\SSL\symcipher\aes_ct.c third_party\XboxTLS\SSL\symcipher\aes_ct_enc.c third_party\XboxTLS\SSL\symcipher\aes_ct_ctr.c third_party\XboxTLS\SSL\codec\dec32be.c third_party\XboxTLS\SSL\codec\enc32be.c third_party\XboxTLS\SSL\codec\dec32le.c third_party\XboxTLS\SSL\codec\enc32le.c
set BKUP=manager\backup_crypto.cpp manager\backup_format.cpp manager\backup_data.cpp manager\backup_job.cpp src\wifi\wifi_ini.cpp src\wifi\wifi_crypto.cpp
cl %CF% /Fo"%DEST%\obj\\" /Fe"%DEST%\obj\dash_captures.exe" tests\host\dash_captures.cpp src\pad_map_parse.cpp src\title_profile_parse.cpp /O2 /EHa /DPADSCREEN_TEST /DOSK_TEST /DXDK_APP /DSCREEN_PROBE /DGetTickCount=FakeTickCount /Itests\host /Itests\host\xdk_stub /Ithird_party\XboxTLS manager\backup_screen.cpp manager\cloud_screen.cpp manager\device_screen.cpp manager\plugin_screen.cpp manager\ipc_client.cpp manager\osk.cpp manager\osk_view.cpp manager\pad_art.cpp manager\pad_view.cpp manager\pad_cfg.cpp manager\pad_wizard.cpp manager\pad_draw.cpp manager\pad_screen.cpp manager\profile_cfg.cpp manager\profile_screen.cpp manager\ui_msg.cpp manager\wifi_text.cpp manager\wizard_bt.cpp manager\wizard_ui.cpp manager\wizard_wifi.cpp manager\compact_ui.cpp manager\i18n.cpp manager\renderer.cpp manager\stb_image_impl.cpp src\mousehook\camera_learn.cpp third_party\qrcodegen\qrcodegen.c %BKUP% %BSSL% /link user32.lib >"%DEST%\obj\build.log"
if errorlevel 1 (type "%DEST%\obj\build.log" & exit /b 1)
"%DEST%\obj\dash_captures.exe" "%DEST%"
exit /b %errorlevel%
