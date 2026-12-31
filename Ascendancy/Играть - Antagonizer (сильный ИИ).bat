@echo off
rem Ascendancy with the Antagonizer AI module, Ukrainian, neural upscaling
cd /d "%~dp0"
start "" powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "tools\run.ps1" -Mode neural -Exe ANTAG.EXE -Lang ua
