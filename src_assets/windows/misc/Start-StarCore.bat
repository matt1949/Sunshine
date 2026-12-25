@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"

rem 安装服务、修改防火墙和重启服务都需要管理员权限。
net session >nul 2>&1
if errorlevel 1 (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

rem 换目录或覆盖安装后，旧规则仍指向旧 sunshine.exe，必须为当前程序重新放行。
call "%~dp0scripts\add-firewall-rule.bat"
if errorlevel 1 (
    echo.
    echo 防火墙规则添加失败，请确认当前窗口具有管理员权限。
    pause
    exit /b 1
)

rem 端口已经可连接时无需重启服务，但上面的防火墙修复仍然必须执行。
powershell.exe -NoProfile -Command "$c=[Net.Sockets.TcpClient]::new(); try { if ($c.ConnectAsync('127.0.0.1',47990).Wait(1500) -and $c.Connected) { exit 0 } } catch {} finally { $c.Dispose() }; exit 1"
if not errorlevel 1 (
    start "" "https://localhost:47990"
    exit /b 0
)

call "%~dp0scripts\install-service.bat" --autostart
if errorlevel 1 (
    echo.
    echo StarCore 服务启动失败，请检查 scripts\install-service.bat 的输出。
    pause
    exit /b 1
)

rem 服务 RUNNING 只代表外层 sunshinesvc 正在运行，必须继续确认 Sunshine 子进程已监听端口。
set "WAIT_COUNT=0"
:wait_for_port
powershell.exe -NoProfile -Command "$c=[Net.Sockets.TcpClient]::new(); try { if ($c.ConnectAsync('127.0.0.1',47990).Wait(1000) -and $c.Connected) { exit 0 } } catch {} finally { $c.Dispose() }; exit 1"
if not errorlevel 1 goto ready
set /a WAIT_COUNT+=1 >nul
if %WAIT_COUNT% LSS 30 (
    timeout /t 1 /nobreak >nul
    goto wait_for_port
)

echo.
echo StarCore 未能监听 47990 端口，客户端将无法发现主机。
sc query SunshineService
tasklist /FI "IMAGENAME eq sunshine.exe"
tasklist /FI "IMAGENAME eq sunshinesvc.exe"
echo 请提供 config\sunshine.log；服务启动日志位于 C:\Windows\Temp\sunshine.log。
pause
exit /b 1

:ready
start "" "https://localhost:47990"
exit /b 0
