@echo off
rem Double-click to build the latest changes into the "build" folder (incremental).
cd /d "%~dp0"
echo Building Breach...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1"
if exist "assets" robocopy "assets" "build\assets" /E /NFL /NDL /NJH /NJS >nul
echo.
if errorlevel 1 (echo Build step finished.) 
echo Output: %~dp0build\Breach.exe
pause
