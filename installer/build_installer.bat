@echo off
setlocal
cd /d "%~dp0"
set CSC=C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe
if not exist "%CSC%" (
    echo [ERROR] .NET Framework 4.0 csc.exe not found!
    exit /b 1
)
if not exist ..\build\bt360.xex (
    echo [ERROR] Build bt360.xex first!
    exit /b 1
)
if not exist ..\build\bt360_manager.xex (
    echo [ERROR] Build bt360_manager.xex first!
    exit /b 1
)

echo [BT360_INSTALLER] Compiling standalone Windows Guided Installer (BT360_Installer.exe)...
"%CSC%" /nologo /target:winexe /optimize+ /warn:4 /warnaserror+ ^
    /out:..\build\BT360_Installer.exe ^
    /r:System.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll ^
    /resource:..\build\bt360.xex,bt360.xex ^
    /resource:..\build\bt360_manager.xex,bt360_manager.xex ^
    Program.cs
if errorlevel 1 exit /b 1
echo [BT360_INSTALLER] Built ..\build\BT360_Installer.exe OK!
