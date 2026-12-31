@echo off
rem Ascendancy, DOSBox xBR upscaling shader (no Magpie)
cd /d "%~dp0.."
start "" powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "tools\run.ps1" -Mode hd -Exe ASCEND.EXE -Lang ua
