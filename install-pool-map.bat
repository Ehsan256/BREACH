@echo off
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-pool-map.ps1" %*
set "result=%errorlevel%"
if not "%result%"=="0" echo Pool Day setup failed. Read the error above and retry.
echo.
pause
exit /b %result%
