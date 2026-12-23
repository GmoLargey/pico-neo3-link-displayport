@echo off
set "M=%LOCALAPPDATA%\n3ldp\bin\win64\n3ldp_mirror.exe"
if not exist "%M%" (
  echo Run "2 - Install on PC" first.
  pause
  exit /b 1
)
start "" "%M%"
