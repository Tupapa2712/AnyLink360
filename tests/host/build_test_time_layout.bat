@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
rem Compila y ejecuta las pruebas host de reloj monotono / layout / texto.
setlocal
set ROOT=%~dp0..\..
set TESTDIR=%~dp0
cd /d "%TESTDIR%"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /EHsc /W3 /I "%ROOT%" test_time_layout.cpp /Fe:test_time_layout.exe
if errorlevel 1 exit /b 1
test_time_layout.exe
exit /b %ERRORLEVEL%
