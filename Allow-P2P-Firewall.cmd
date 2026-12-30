@echo off
setlocal
echo Adding Windows Firewall rules for GTAVI-P2P-Coop (UDP port 7777 + p2p_server.exe)...
net session >nul 2>&1
if %errorlevel% neq 0 (
    echo Requesting Administrator permission...
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b 0
)
netsh advfirewall firewall delete rule name="GTAVI-P2P-Coop UDP 7777" >nul 2>&1
netsh advfirewall firewall delete rule name="GTAVI-P2P-Coop Server" >nul 2>&1
netsh advfirewall firewall add rule name="GTAVI-P2P-Coop UDP 7777" dir=in action=allow protocol=UDP localport=7777 profile=any
netsh advfirewall firewall add rule name="GTAVI-P2P-Coop UDP 7777" dir=out action=allow protocol=UDP localport=7777 profile=any
if exist "%~dp0shvi\p2p_server.exe" (
    netsh advfirewall firewall add rule name="GTAVI-P2P-Coop Server" dir=in action=allow program="%~dp0shvi\p2p_server.exe" profile=any
    netsh advfirewall firewall add rule name="GTAVI-P2P-Coop Server" dir=out action=allow program="%~dp0shvi\p2p_server.exe" profile=any
)
if exist "%LOCALAPPDATA%\Suspect\mods\shvi\p2p_server.exe" (
    netsh advfirewall firewall add rule name="GTAVI-P2P-Coop Server" dir=in action=allow program="%LOCALAPPDATA%\Suspect\mods\shvi\p2p_server.exe" profile=any
    netsh advfirewall firewall add rule name="GTAVI-P2P-Coop Server" dir=out action=allow program="%LOCALAPPDATA%\Suspect\mods\shvi\p2p_server.exe" profile=any
)
echo.
echo [OK] Windows Firewall now allows UDP port 7777 and p2p_server.exe (Private, Public, Radmin/Tailscale VPN).
echo.
pause
