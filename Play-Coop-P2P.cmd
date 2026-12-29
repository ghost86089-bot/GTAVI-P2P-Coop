@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Configure-P2P.ps1" -Launch %*
