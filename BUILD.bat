@echo off
rem Double-click to build the latest changes into the "build" folder (incremental).
rem Installs the g++ toolchain (w64devkit) first if it is missing.
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0ensure-toolchain.ps1"
if errorlevel 1 (
  echo Toolchain setup failed.
  pause
  exit /b 1
)
echo Building Breach...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1"
if exist "assets" robocopy "assets" "build\assets" /E /NFL /NDL /NJH /NJS >nul
echo.
echo Output: %~dp0build\Breach.exe
pause
