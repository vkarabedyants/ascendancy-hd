@echo off
rem Ascendancy, original English text, neural upscaling
cd /d "%~dp0"
start "" powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "tools\run.ps1" -Mode neural -Exe ASCEND.EXE -Lang en
