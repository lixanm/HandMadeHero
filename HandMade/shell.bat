@echo off
rem Open a VS2022 x64 developer prompt and add the project build command.
call "%~dp0vs2022.bat"
if errorlevel 1 exit /b 1
set "PATH=%~dp0;%PATH%"
echo [shell] Use build.bat to build both projects, or build.bat game for the DLL.
cmd /k
