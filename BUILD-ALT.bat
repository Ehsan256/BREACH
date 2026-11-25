@echo off
setlocal
rem Double-click for a second, independent incremental build into the "build-alt" folder.
rem Uses its own output dir, objects and build lock, so it never collides with BUILD.bat ("build" folder).
set "BREACH_PAUSE=1"
set "BREACH_BUILD_OPTIONS="
set "BREACH_OUT=build-alt"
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
echo Building Breach into %BREACH_OUT%...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" -Out "%BREACH_OUT%" %BREACH_BUILD_OPTIONS%
if not "%errorlevel%"=="0" goto failed
echo.
echo Output: %~dp0%BREACH_OUT%\Breach.exe
if "%BREACH_PAUSE%"=="1" pause
exit /b 0
:failed
echo Build failed. Read the error above; no ready-to-play build was confirmed.
if "%BREACH_PAUSE%"=="1" pause
exit /b 1
