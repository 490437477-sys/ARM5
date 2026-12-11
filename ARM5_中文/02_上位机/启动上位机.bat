@echo off
chcp 65001 >nul
title ARM5 机械臂上位机
cd /d "%~dp0"

set "PYEXE="
set "PYARG="

rem ---------- 1. 找一个可用的 Python ----------
rem 1a. 用户级安装目录（Python312、Python312-32 等各种写法）
for /d %%D in ("%LOCALAPPDATA%\Programs\Python\Python3*") do (
    if exist "%%~fD\python.exe" if not defined PYEXE set "PYEXE=%%~fD\python.exe"
)
rem 1b. 全局安装目录
if not defined PYEXE for /d %%D in ("%ProgramFiles%\Python3*") do (
    if exist "%%~fD\python.exe" if not defined PYEXE set "PYEXE=%%~fD\python.exe"
)
if not defined PYEXE for /d %%D in ("%ProgramFiles(x86)%\Python3*") do (
    if exist "%%~fD\python.exe" if not defined PYEXE set "PYEXE=%%~fD\python.exe"
)
rem 1c. py 启动器
if not defined PYEXE (
    py -3 -c "import sys" >nul 2>nul
    if not errorlevel 1 (set "PYEXE=py" & set "PYARG=-3")
)
rem 1d. PATH 里的 python
if not defined PYEXE (
    python -c "import sys" >nul 2>nul
    if not errorlevel 1 set "PYEXE=python"
)

if not defined PYEXE (
    echo.
    echo   [!] 没有找到 Python。
    echo.
    echo   这个上位机需要 Python 3.10 或更新版本。
    echo   请到 https://www.python.org/downloads/ 下载安装，
    echo   安装第一步一定要勾选 "Add python.exe to PATH"。
    echo.
    echo   装好后再双击本文件即可。
    echo.
    pause
    exit /b 1
)

rem ---------- 2. 检查串口库，缺了就装 ----------
"%PYEXE%" %PYARG% -c "import serial" >nul 2>nul
if errorlevel 1 (
    echo 首次运行，正在安装串口库 pyserial，请稍等 ...
    "%PYEXE%" %PYARG% -m pip install pyserial
    if errorlevel 1 (
        echo.
        echo   [!] 自动安装失败，请连上网后手动执行：
        echo       "%PYEXE%" %PYARG% -m pip install pyserial
        echo.
        pause
        exit /b 1
    )
)

rem ---------- 3. 启动 ----------
start "" "%PYEXE%" %PYARG% "arm_serial_host.py"
exit /b 0