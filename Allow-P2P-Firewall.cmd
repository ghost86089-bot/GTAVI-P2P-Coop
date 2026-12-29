@echo off
setlocal
echo Adding Windows Firewall rule for GTAVI-P2P-Coop (UDP port 7777)...
net session >nul 2>&1
if %errorlevel% neq 0 (
    echo Requesting Administrator permission...
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b 0
)
netsh advfirewall firewall delete rule name="GTAVI-P2P-Coop UDP 7777" >nul 2>&1
netsh advfirewall firewall add rule name="GTAVI-P2P-Coop UDP 7777" dir=in action=allow protocol=UDP localport=7777 profile=any
netsh advfirewall firewall add rule name="GTAVI-P2P-Coop UDP 7777" dir=out action=allow protocol=UDP localport=7777 profile=any
echo.
echo [OK] Windows Firewall now allows UDP port 7777 (Private, Public, Radmin/Tailscale VPN).
echo.
pause
