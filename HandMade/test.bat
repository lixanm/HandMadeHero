@echo off
rem Build and run the same headless checks for every solution configuration.
rem No controller, sound device, Visual Studio UI, or extra test framework needed.
setlocal
call "%~dp0vs2022.bat"
if errorlevel 1 exit /b 1
for %%A in (x64 x86) do (
  for %%C in (Debug Release) do (
    call :check %%A %%C
    if errorlevel 1 exit /b 1
  )
)
echo ==== [test] PASS: Debug + Release, x64 + x86 ====
exit /b 0

:check
call "%~dp0build.bat" %1 %2
if errorlevel 1 exit /b 1
set "OUT=%~dp0..\x64\%2"
if /i "%1"=="x86" set "OUT=%~dp0..\%2"
echo ==== [test] %1 %2 ====
"%OUT%\HandMade.exe" --self-test
rem CMD can report an exception such as 0xC0000005 as a negative exit code.
set "TEST_RESULT=%errorlevel%"
if not "%TEST_RESULT%"=="0" (
  echo ==== [test] FAILED: %1 %2, exit code %TEST_RESULT% ====
  exit /b 1
)
exit /b 0
