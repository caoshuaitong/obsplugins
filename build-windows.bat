@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
set "PATH=C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
cd /d "%~dp0"
echo ==== Configure ====
cmake --preset windows-x64
if errorlevel 1 exit /b 1
echo ==== Build ====
cmake --build --preset windows-x64
if errorlevel 1 exit /b 1
echo ==== Package installer ====
set "DIST=%cd%\dist\jingyu-live-login-windows"
set "RUNDIR=%cd%\build_x64\rundir\RelWithDebInfo"
if not exist "%RUNDIR%\jingyu-live-login.dll" (
  echo 未找到编译产物: %RUNDIR%\jingyu-live-login.dll
  exit /b 1
)
rmdir /s /q "%DIST%" 2>nul
mkdir "%DIST%\jingyu-live-login\bin\64bit"
mkdir "%DIST%\jingyu-live-login\data"
copy /Y "%RUNDIR%\jingyu-live-login.dll" "%DIST%\jingyu-live-login\bin\64bit\" >nul
xcopy /E /I /Y "%RUNDIR%\jingyu-live-login\*" "%DIST%\jingyu-live-login\data\" >nul
copy /Y "%cd%\installer\windows\install.bat" "%DIST%\install.bat" >nul
copy /Y "%cd%\installer\windows\uninstall.bat" "%DIST%\uninstall.bat" >nul
copy /Y "%cd%\installer\windows\install.ps1" "%DIST%\install.ps1" >nul
echo.
echo 安装包已生成: %DIST%
echo 把该文件夹发给用户，双击 install.bat 即可安装。
echo ==== Done ====
