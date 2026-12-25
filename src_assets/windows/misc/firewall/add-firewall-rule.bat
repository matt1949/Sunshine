@echo off

rem Get sunshine root directory
for %%I in ("%~dp0\..") do set "ROOT_DIR=%%~fI"

set RULE_NAME=Sunshine
set PROGRAM_BIN="%ROOT_DIR%\sunshine.exe"

rem Delete only rules for the current executable to keep repeated launches idempotent.
netsh advfirewall firewall delete rule name=%RULE_NAME% program=%PROGRAM_BIN% >nul 2>&1

rem Add the rule
netsh advfirewall firewall add rule name=%RULE_NAME% dir=in action=allow protocol=tcp program=%PROGRAM_BIN% enable=yes
if errorlevel 1 exit /b 1
netsh advfirewall firewall add rule name=%RULE_NAME% dir=in action=allow protocol=udp program=%PROGRAM_BIN% enable=yes
if errorlevel 1 exit /b 1
