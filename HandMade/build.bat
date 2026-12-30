@echo off
rem Same VS solution as F7. Use "build.bat game" while the host is running.
rem No compiler or linker flags here. Keep this file ASCII-only.
setlocal
set "CONFIG=Debug"
set "ARCH=x64"
set "TARGET=Build"
:parse
if "%~1"=="" goto build
if /i "%~1"=="debug"   (set "CONFIG=Debug"& goto next)
if /i "%~1"=="release" (set "CONFIG=Release"& goto next)
if /i "%~1"=="x64"     (set "ARCH=x64"& goto next)
if /i "%~1"=="x86"     (set "ARCH=x86"& goto next)
if /i "%~1"=="game"    (set "TARGET=HandMadeGame"& goto next)
echo Usage: build.bat [debug^|release] [x64^|x86] [game]
exit /b 2
:next
shift /1
goto parse

:build
call "%~dp0vs2022.bat"
if errorlevel 1 exit /b 1
pushd "%~dp0.." || exit /b 1
echo ==== [build] HandMade.sln  %CONFIG% %ARCH%  %TARGET% ====
msbuild HandMade.sln /t:%TARGET% /p:Configuration=%CONFIG% /p:Platform=%ARCH% /v:minimal /nologo
set "BUILD_RESULT=%errorlevel%"
popd
if not "%BUILD_RESULT%"=="0" (
  echo ==== [build] FAILED, exit code %BUILD_RESULT% ====
  exit /b %BUILD_RESULT%
)
set "OUT=x64\%CONFIG%"
if "%ARCH%"=="x86" set "OUT=%CONFIG%"
if "%TARGET%"=="Build" echo ==== [build] OK: %OUT%\HandMade.exe ====
echo ==== [build] OK: %OUT%\HandMadeGame.dll ====
exit /b 0
