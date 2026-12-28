@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
setlocal
set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
call "%XEDK%\bin\win32\xdkvars.bat" >nul
cd /d "%~dp0"
if not exist build mkdir build
copy /Y "build_config\anylink.xex.xml" "build\anylink.xex.xml" >nul
if errorlevel 1 exit /b 1
set MSB="C:\Windows\Microsoft.NET\Framework\v4.0.30319\MSBuild.exe"

echo === VARIANTE RGH/JTAG: UsbdSecPatch incluido (aplica si falta, reversible) ===
%MSB% "AnyLink360.sln" /p:Configuration=Release /p:Platform="Xbox 360" /p:AnyLinkUsbdSec=1 /t:Rebuild /v:minimal /m
if errorlevel 1 exit /b 1
copy /Y "build\AnyLink360.xex" "build\AnyLink360_RGH_JTAG.xex" >nul
if errorlevel 1 exit /b 1
copy /Y "build\AnyLink360.xex" "build\AnyLink360_RGH.xex" >nul
if errorlevel 1 exit /b 1
copy /Y "Release\AnyLink360.dll" "build\AnyLink360_RGH_JTAG.dll" >nul

echo === VARIANTE XeUnshackle/ABadAvatar: sin UsbdSecPatch (usa el del sistema) ===
%MSB% "AnyLink360.sln" /p:Configuration=Release /p:Platform="Xbox 360" /p:AnyLinkUsbdSec=0 /t:Rebuild /v:minimal /m
if errorlevel 1 exit /b 1
copy /Y "build\AnyLink360.xex" "build\AnyLink360_XeUnshackle.xex" >nul
if errorlevel 1 exit /b 1
copy /Y "Release\AnyLink360.dll" "build\AnyLink360_XeUnshackle.dll" >nul

echo === VARIANTE Peer Pressure + pploader (RGH config, experimental) ===
%MSB% "AnyLink360.sln" /p:Configuration=Release /p:Platform="Xbox 360" /p:AnyLinkUsbdSec=1 /p:AnyLinkPeerPressure=1 /t:Rebuild /v:minimal /m
if errorlevel 1 exit /b 1
copy /Y "build\AnyLink360.xex" "build\AnyLink360_PeerPressure.xex" >nul
if errorlevel 1 exit /b 1
copy /Y "Release\AnyLink360.dll" "build\AnyLink360_PeerPressure.dll" >nul

echo BUILD_VARIANTS_OK
exit /b 0
