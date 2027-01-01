@echo off
setlocal
cd /d "%~dp0"
rem "test.bat ci" (used by GitHub Actions): no pause.
set "CI_MODE="
if /i "%~1"=="ci" set "CI_MODE=1"
rem Builds and runs the automated tests (no administrator rights needed; a running ClientManager is not touched).
set "PATH=%SystemRoot%\system32;%SystemRoot%;%SystemRoot%\System32\Wbem;%SystemRoot%\System32\WindowsPowerShell\v1.0\"

set "VSDEV="
for %%E in (Community Professional Enterprise BuildTools Preview) do if not defined VSDEV if exist "%ProgramFiles%\Microsoft Visual Studio\2022\%%E\Common7\Tools\VsDevCmd.bat" set "VSDEV=%ProgramFiles%\Microsoft Visual Studio\2022\%%E\Common7\Tools\VsDevCmd.bat"
if defined VSDEV goto :havevs
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSW%" for /f "usebackq delims=" %%I in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDEV=%%I\Common7\Tools\VsDevCmd.bat"
:havevs
if not defined VSDEV goto :novs
if not exist "%VSDEV%" goto :novs
call "%VSDEV%" -arch=x64 -host_arch=x64 >nul

cl.exe /nologo /O1 /MT /EHsc /utf-8 /W3 tests.cpp user32.lib gdi32.lib shell32.lib advapi32.lib winmm.lib /link /OUT:tests.exe /SUBSYSTEM:CONSOLE /MACHINE:X64
if errorlevel 1 goto :failed
tests.exe
set "TESTRC=%ERRORLEVEL%"
del tests.obj tests.exe >nul 2>&1
if not defined CI_MODE pause
exit /b %TESTRC%

:novs
echo [Error] Visual Studio 2022 C++ build tools (Desktop development with C++) not found!
if not defined CI_MODE pause
exit /b 1

:failed
echo [Error] Test build failed! Please send the error lines above.
if not defined CI_MODE pause
exit /b 1
