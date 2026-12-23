@echo off
setlocal
cd /d "%~dp0"

rem StarCore runs in the Windows service, so closing this launcher never stops streaming.
sc query SunshineService 2>nul | find "RUNNING" >nul
if not errorlevel 1 (
    start "" "https://localhost:47990"
    exit /b 0
)

rem Installing or starting the service requires elevation.
net session >nul 2>&1
if errorlevel 1 (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

call "%~dp0scripts\install-service.bat" --autostart
if errorlevel 1 (
    echo.
    echo Failed to start the StarCore service. See scripts\install-service.bat.
    pause
    exit /b 1
)

start "" "https://localhost:47990"
exit /b 0
