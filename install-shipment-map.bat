@echo off
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-shipment-map.ps1" %*
set "result=%errorlevel%"
if not "%result%"=="0" echo SHIPMENT - SOURCE setup failed. Read the error above and retry.
echo.
rem build.bat owns the final pause when invoking this installer automatically.
if not "%BREACH_MAP_SETUP_NO_PAUSE%"=="1" pause
exit /b %result%
