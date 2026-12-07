@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0repair-main.ps1" -Repository "%~dp0."
set "BREACH_REPAIR_EXIT=%ERRORLEVEL%"
if /I not "%~1"=="--no-pause" pause
exit /b %BREACH_REPAIR_EXIT%
