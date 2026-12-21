@echo off
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Action uninstall
if errorlevel 1 (
  echo.
  echo Uninstall failed.
  pause
)
