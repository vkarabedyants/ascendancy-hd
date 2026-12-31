@echo off
rem Ascendancy in Ukrainian, neural upscaling (Magpie, CuNNy-DN)
cd /d "%~dp0"
start "" powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "tools\run.ps1" -Mode neural -Exe ASCEND.EXE -Lang ua
