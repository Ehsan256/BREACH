@echo off
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-cs16-ak.ps1" %*
set "BREACH_AK_EXIT=%errorlevel%"
if not "%BREACH_AK_SETUP_NO_PAUSE%"=="1" pause
exit /b %BREACH_AK_EXIT%
