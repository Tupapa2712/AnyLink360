@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
REM AnyLink 360 v6.1 installer launcher
REM Runs the PowerShell installer with the execution policy bypassed,
REM so it works with a simple double-click.
title AnyLink 360 - Installer v6.1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0AnyLink360_Installer.ps1"
echo.
echo Press any key to close...
pause >nul

