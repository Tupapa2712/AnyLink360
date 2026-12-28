@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
setlocal
set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
call "%XEDK%\bin\win32\xdkvars.bat" >nul
cd /d "%~dp0"
set BIN=%XEDK%\bin\win32

if not exist "build\AnyLink360Manager" mkdir "build\AnyLink360Manager"
"%BIN%\imagexex.exe" /nologo /config:"manager\xex.xml" /out:"build\AnyLink360Manager\default.xex" "manager\Release\AnyLink360Manager.exe"
if errorlevel 1 exit /b 1
"tools\xextool.exe" -m r -e d -c b -r a "build\AnyLink360Manager\default.xex"
if errorlevel 1 exit /b 1
echo MANAGER_XEX_OK
exit /b 0
