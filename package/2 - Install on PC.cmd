@echo off
setlocal
title Neo 3 Link DisplayPort - PC
set "N3L=%~dp0pc\install.ps1"
if not exist "%N3L%" (
  echo Please unpack the whole zip file first: right-click it, choose "Extract All...", then start this file from the unpacked folder.
  echo.
  pause
  exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -Command "try { & $env:N3L  } catch { Write-Host; Write-Host $_.Exception.Message -ForegroundColor Red; exit 1 }"
set "R=%errorlevel%"
echo.
if not "%R%"=="0" (echo It did NOT finish. See the message above.) else (echo PC finished. Start DisplayPort mode on the headset, then SteamVR.)
echo.
if not defined N3L_NOPAUSE pause
exit /b %R%
