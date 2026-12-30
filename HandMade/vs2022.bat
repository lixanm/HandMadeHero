@echo off
rem Called by build.bat and shell.bat. Leave the VS environment in the caller.
if "%VisualStudioVersion%"=="17.0" if defined VCToolsInstallDir if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" exit /b 0
set "HANDMADE_VS="
set "HANDMADE_WHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%HANDMADE_WHERE%" for /f "delims=" %%V in ('"%HANDMADE_WHERE%" -latest -products * -version [17.0^,18.0^) -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set "HANDMADE_VS=%%V"
if not defined HANDMADE_VS set "HANDMADE_VS=%ProgramFiles%\Microsoft Visual Studio\2022\Professional"
if not exist "%HANDMADE_VS%\Common7\Tools\VsDevCmd.bat" (
  echo [build] Visual Studio 2022 C++ tools not found. Install Desktop development with C++.
  exit /b 1
)
call "%HANDMADE_VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -no_logo
exit /b %errorlevel%
