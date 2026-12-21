@echo off
cd /d "%~dp0"
if /I "%~1"=="uninstall" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Action uninstall
  goto :end
)
if /I "%~1"=="upgrade" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Action upgrade
  goto :end
)
if /I "%~1"=="install" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Action install
  goto :end
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1"
:end
if errorlevel 1 (
  echo.
  echo Installer exited with an error.
  pause
)
