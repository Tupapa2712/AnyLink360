@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
setlocal
set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
call "%XEDK%\bin\win32\xdkvars.bat" >nul
set INCLUDE=%XEDK%\include\xbox;%XEDK%\include\xbox\sys
set LIB=%XEDK%\lib\xbox
cd /d "%~dp0manager"

set BIN=%XEDK%\bin\win32
set OUT=Release\tlsbuild

echo === XboxTLS / BearSSL (C) ===
if exist "%OUT%" rmdir /s /q "%OUT%"
mkdir "%OUT%"
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O2 /GF /Gm- /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /I..\third_party\XboxTLS /I..\third_party\XboxTLS\SSL /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo%OUT%\ /TC @xboxtls_sources.rsp
if errorlevel 1 goto fail

echo === XboxTLS.cpp ===
"%BIN%\cl.exe" /c /nologo /W3 /WX- /O2 /GF /Gm- /EHsc /MT /GS /Gy /fp:fast /fp:except- /Zc:wchar_t /Zc:forScope /GR- /openmp- /D NDEBUG /D _XBOX /D XBOX /I. /I..\src /I..\third_party\XboxTLS /I..\third_party\XboxTLS\SSL /FI"%XEDK%\include\xbox\xbox_intellisense_platform.h" /Fo%OUT%\ /TP ..\third_party\XboxTLS\XboxTLS.cpp
if errorlevel 1 goto fail

echo === lib xboxtls_xbox.lib ===
"%BIN%\lib.exe" /nologo /OUT:..\third_party\XboxTLS\xboxtls_xbox.lib %OUT%\*.obj
if errorlevel 1 goto fail

echo XBOXTLS_LIB_OK
exit /b 0
:fail
echo XBOXTLS_LIB_FAIL
exit /b 1
