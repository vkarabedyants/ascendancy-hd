@echo off
rem Ascendancy, CRT monitor emulation
cd /d "%~dp0.."
start "" powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "tools\run.ps1" -Mode crt -Exe ASCEND.EXE -Lang ua
