@echo off
chcp 65001 >nul
title ARM5 - upravlenie manipulyatorom
cd /d "%~dp0"

set "PYEXE="
set "PYARG="

rem ---------- 1. Ищем рабочий Python ----------
rem 1a. Пользовательская установка (Python312, Python312-32 и т.п.)
for /d %%D in ("%LOCALAPPDATA%\Programs\Python\Python3*") do (
    if exist "%%~fD\python.exe" if not defined PYEXE set "PYEXE=%%~fD\python.exe"
)
rem 1b. Общая установка
if not defined PYEXE for /d %%D in ("%ProgramFiles%\Python3*") do (
    if exist "%%~fD\python.exe" if not defined PYEXE set "PYEXE=%%~fD\python.exe"
)
if not defined PYEXE for /d %%D in ("%ProgramFiles(x86)%\Python3*") do (
    if exist "%%~fD\python.exe" if not defined PYEXE set "PYEXE=%%~fD\python.exe"
)
rem 1c. Запускатель py
if not defined PYEXE (
    py -3 -c "import sys" >nul 2>nul
    if not errorlevel 1 (set "PYEXE=py" & set "PYARG=-3")
)
rem 1d. python из PATH
if not defined PYEXE (
    python -c "import sys" >nul 2>nul
    if not errorlevel 1 set "PYEXE=python"
)

if not defined PYEXE (
    echo.
    echo   [!] Python не найден.
    echo.
    echo   Для этой программы нужен Python 3.10 или новее.
    echo   Скачайте его с https://www.python.org/downloads/ ,
    echo   при установке обязательно отметьте "Add python.exe to PATH".
    echo.
    echo   После установки запустите этот файл снова.
    echo.
    pause
    exit /b 1
)

rem ---------- 2. Проверяем библиотеку порта, при отсутствии ставим ----------
"%PYEXE%" %PYARG% -c "import serial" >nul 2>nul
if errorlevel 1 (
    echo Первый запуск: устанавливаем библиотеку pyserial, подождите ...
    "%PYEXE%" %PYARG% -m pip install pyserial
    if errorlevel 1 (
        echo.
        echo   [!] Автоустановка не удалась. Подключите интернет и выполните вручную:
        echo       "%PYEXE%" %PYARG% -m pip install pyserial
        echo.
        pause
        exit /b 1
    )
)

rem ---------- 3. Запуск ----------
start "" "%PYEXE%" %PYARG% "arm_serial_host.py"
exit /b 0