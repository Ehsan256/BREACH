@echo off
setlocal
rem Double-click to build the latest changes into the "build" folder (incremental).
rem Installs the compiler and Pool Day locally when needed.
set "BREACH_PAUSE=1"
set "BREACH_BUILD_OPTIONS="
:options
if "%~1"=="" goto build
if /I "%~1"=="--no-pause" (
  set "BREACH_PAUSE=0"
  goto next_option
)
if /I "%~1"=="/no-pause" (
  set "BREACH_PAUSE=0"
  goto next_option
)
if /I "%~1"=="--skip-optional-maps" (
  set "BREACH_BUILD_OPTIONS=-SkipOptionalMaps"
  goto next_option
)
echo Unknown option: %~1
exit /b 2
:next_option
shift /1
goto options
:build
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0ensure-toolchain.ps1"
if not "%errorlevel%"=="0" (
  echo Toolchain setup failed.
  goto failed
)
if defined BREACH_BUILD_OPTIONS goto compile
echo Setting up Pool Day...
rem The standalone installer normally pauses; only the outer build should pause.
set "BREACH_POOL_SETUP_NO_PAUSE=1"
call "%~dp0install-pool-map.bat" -NoSync
if not "%errorlevel%"=="0" goto failed
:compile
echo Building Breach...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %BREACH_BUILD_OPTIONS%
if not "%errorlevel%"=="0" goto failed
echo.
echo Output: %~dp0build\Breach.exe
if "%BREACH_PAUSE%"=="1" pause
exit /b 0
:failed
echo Build failed. Read the error above; no ready-to-play build was confirmed.
if "%BREACH_PAUSE%"=="1" pause
exit /b 1
