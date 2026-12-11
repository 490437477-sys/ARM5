@echo off
chcp 65001 >nul
title ARM5 - controller
cd /d "%~dp0"

set "PYEXE="
set "PYARG="

rem ---------- 1. Locate a working Python ----------
rem 1a. Per-user install (Python312, Python312-32, ...)
for /d %%D in ("%LOCALAPPDATA%\Programs\Python\Python3*") do (
    if exist "%%~fD\python.exe" if not defined PYEXE set "PYEXE=%%~fD\python.exe"
)
rem 1b. System-wide install
if not defined PYEXE for /d %%D in ("%ProgramFiles%\Python3*") do (
    if exist "%%~fD\python.exe" if not defined PYEXE set "PYEXE=%%~fD\python.exe"
)
if not defined PYEXE for /d %%D in ("%ProgramFiles(x86)%\Python3*") do (
    if exist "%%~fD\python.exe" if not defined PYEXE set "PYEXE=%%~fD\python.exe"
)
rem 1c. py launcher
if not defined PYEXE (
    py -3 -c "import sys" >nul 2>nul
    if not errorlevel 1 (set "PYEXE=py" & set "PYARG=-3")
)
rem 1d. python from PATH
if not defined PYEXE (
    python -c "import sys" >nul 2>nul
    if not errorlevel 1 set "PYEXE=python"
)

if not defined PYEXE (
    echo.
    echo   [!] Python not found.
    echo.
    echo   This program needs Python 3.10 or newer.
    echo   Download it from https://www.python.org/downloads/ and
    echo   tick "Add python.exe to PATH" on the first setup screen.
    echo.
    echo   Then run this file again.
    echo.
    pause
    exit /b 1
)

rem ---------- 2. Check the serial library, install if missing ----------
"%PYEXE%" %PYARG% -c "import serial" >nul 2>nul
if errorlevel 1 (
    echo First run: installing pyserial, please wait ...
    "%PYEXE%" %PYARG% -m pip install pyserial
    if errorlevel 1 (
        echo.
        echo   [!] Automatic install failed. Connect to the internet and run:
        echo       "%PYEXE%" %PYARG% -m pip install pyserial
        echo.
        pause
        exit /b 1
    )
)

rem ---------- 3. Launch ----------
start "" "%PYEXE%" %PYARG% "arm_serial_host.py"
exit /b 0