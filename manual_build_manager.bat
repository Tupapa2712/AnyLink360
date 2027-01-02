@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
setlocal
set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
call "%XEDK%\bin\win32\xdkvars.bat" >nul
set INCLUDE=%XEDK%\include\xbox;%XEDK%\include\xbox\sys
set LIB=%XEDK%\lib\xbox
cd /d "%~dp0\manager"

set BIN=%XEDK%\bin\win32
set OUT=Release

if not exist "%OUT%" mkdir "%OUT%"

echo === spac (recursos SPA) ===
"%BIN%\spac.exe" -nologo -noh -o "%OUT%\spa.bin" "AnyLink360Manager.xlast"
if errorlevel 1 goto fail

echo === cl (Manager) ===
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O2 /GF /Gm- /EHsc /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /I. /I..\src /I..\third_party\XboxTLS /I..\third_party\XboxTLS\SSL /I..\third_party\qrcodegen\compat /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo%OUT%\ /TP backup_crypto.cpp backup_data.cpp backup_format.cpp backup_job.cpp backup_screen.cpp backup_task.cpp device_screen.cpp plugin_screen.cpp ftp_server.cpp i18n.cpp ipc_client.cpp manager_app.cpp manager_clock.cpp manager_firmware.cpp manager_https.cpp manager_installer.cpp manager_set.cpp manager_speedtest.cpp manager_update.cpp osk.cpp osk_view.cpp pad_art.cpp pad_cfg.cpp pad_draw.cpp compact_ui.cpp pad_screen.cpp pad_view.cpp pad_wizard.cpp profile_cfg.cpp profile_screen.cpp renderer.cpp stb_image_impl.cpp ui_audio.cpp ui_msg.cpp wifi_text.cpp net_probe.cpp wizard_bt.cpp wizard_ui.cpp wizard_wifi.cpp ..\src\mousehook\camera_learn.cpp ..\src\pad_map_parse.cpp ..\src\title_profile_parse.cpp ..\src\wifi\wifi_ini.cpp ..\src\wifi\wifi_crypto.cpp ..\third_party\qrcodegen\qrcodegen.c
if errorlevel 1 goto fail

"%BIN%\cl.exe" /c /nologo /W3 /WX- /O2 /GF /Gm- /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /I..\src\ampjack\msvc_inc /I..\src\ampjack /I..\src\ampjack\core /I..\src\ampjack\micro-ecc /FIaj_msvc_compat.h /Fo%OUT%\ /TP ..\src\ampjack\micro-ecc\uECC.c
if errorlevel 1 goto fail

rem Correccion de BearSSL 7bea48e: este .obj sustituye al de xboxtls_xbox.lib hasta que se regenere la .lib.
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O2 /GF /Gm- /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /I..\third_party\XboxTLS /I..\third_party\XboxTLS\SSL /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo%OUT%\ /TC ..\third_party\XboxTLS\SSL\ssl\ssl_rec_cbc.c
if errorlevel 1 goto fail

rem XboxTLS.cpp de la 6.2: este .obj sustituye al de xboxtls_xbox.lib hasta que se regenere la .lib.
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O2 /GF /Gm- /EHsc /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /I. /I..\src /I..\third_party\XboxTLS /I..\third_party\XboxTLS\SSL /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo%OUT%\ /TP ..\third_party\XboxTLS\XboxTLS.cpp
if errorlevel 1 goto fail

echo === link (Manager) ===
"%BIN%\link.exe" /XEX:NO /PDBALTPATH:%%_PDB%% /OUT:"%OUT%\AnyLink360Manager.exe" /STACK:262144,262144 /OPT:REF /OPT:ICF /ignore:4089 d3d9.lib xaudio2.lib xmcore.lib xapilib.lib xboxkrnl.lib xnet.lib "..\third_party\XboxTLS\xboxtls_xbox.lib" "%OUT%\*.obj"
if errorlevel 1 goto fail

echo MANAGER_BUILD_OK
exit /b 0
:fail
echo MANAGER_BUILD_FAIL
exit /b 1
