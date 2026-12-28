@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Pruebas del instalador de PC, sin consola y sin tocar ninguna unidad real.
rem Uso: tests\installer\run.cmd [carpeta de salida]   (por defecto build\installer_tests)
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%ROOT%\build\installer_tests"
if not exist "%OUT%" mkdir "%OUT%"
set "VC=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
set "TOOL="
if not exist "%VC%" goto net
call "%VC%" >nul
cl /nologo /EHsc /W3 /O1 /D_CRT_SECURE_NO_WARNINGS /I "%ROOT%\src" "/Fo%OUT%\\" "/Fe%OUT%\set_tool.exe" "%~dp0set_tool.cpp" || exit /b 1
set TOOL="%OUT%\set_tool.exe"
:net
if not defined TOOL echo AVISO: sin compilador de C++ no se prueba la compatibilidad con la consola.
dotnet build "%~dp0installer_tests.csproj" -c Release -o "%OUT%\bin" "-p:BaseIntermediateOutputPath=%OUT%\obj/" -nologo -v q || exit /b 1
"%OUT%\bin\installer_tests.exe" "%OUT%\work" "%ROOT%" %TOOL%
exit /b %errorlevel%
