@echo off
rem Ascendancy, sharp pixels
cd /d "%~dp0.."
start "" powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "tools\run.ps1" -Mode sharp -Exe ASCEND.EXE -Lang ua
