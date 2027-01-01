@echo off
setlocal
cd /d "%~dp0"
rem "build.bat ci" (used by GitHub Actions): no elevation, no pause, does not touch a running ClientManager.
set "CI_MODE="
if /i "%~1"=="ci" set "CI_MODE=1"
if defined CI_MODE goto GotAdmin
:: Auto-elevate (so the build can stop a running elevated ClientManager.exe)
>nul 2>&1 "%SYSTEMROOT%\system32\cacls.exe" "%SYSTEMROOT%\system32\config\system"
if '%errorlevel%' NEQ '0' goto UACPrompt
goto GotAdmin

:UACPrompt
echo Set UAC = CreateObject("Shell.Application") > "%temp%\getadmin.vbs"
echo UAC.ShellExecute "%~s0", "", "", "runas", 1 >> "%temp%\getadmin.vbs"
"%temp%\getadmin.vbs"
del "%temp%\getadmin.vbs"
exit /B

:GotAdmin
cd /d "%~dp0"

if defined CI_MODE goto :stopped
rem Ask a running ClientManager to exit normally first (so it can restore the game's icon, priority and pause state),
rem and only force-kill it if it is still running afterwards.
if exist ClientManager.exe start "" /wait ClientManager.exe /exit
tasklist /fi "imagename eq ClientManager.exe" 2>nul | find /i "ClientManager.exe" >nul
if not errorlevel 1 taskkill /f /im ClientManager.exe >nul 2>&1
timeout /t 1 /nobreak >nul
:stopped

:: Clean PATH so a stray link.exe (e.g. from Git) cannot hijack the MSVC linker
set "PATH=%SystemRoot%\system32;%SystemRoot%;%SystemRoot%\System32\Wbem;%SystemRoot%\System32\WindowsPowerShell\v1.0\"

set "VSDEV="
for %%E in (Community Professional Enterprise BuildTools Preview) do if not defined VSDEV if exist "%ProgramFiles%\Microsoft Visual Studio\2022\%%E\Common7\Tools\VsDevCmd.bat" set "VSDEV=%ProgramFiles%\Microsoft Visual Studio\2022\%%E\Common7\Tools\VsDevCmd.bat"
if defined VSDEV goto :havevs
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSW%" for /f "usebackq delims=" %%I in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDEV=%%I\Common7\Tools\VsDevCmd.bat"
:havevs
if not defined VSDEV goto :novs
if not exist "%VSDEV%" goto :novs

echo Loading Visual Studio x64 C++ environment...
call "%VSDEV%" -arch=x64 -host_arch=x64 >nul

set "RESFILE="
rem Sources live in src\ (the resource script finds version.h and icon.ico next to itself); the .exe is built here in the root folder.
if exist src\ClientManager.rc (
    pushd src
    rc.exe /nologo /fo "..\ClientManager.res" ClientManager.rc
    popd
    if exist ClientManager.res set "RESFILE=ClientManager.res"
)

rem A release built by CI must not silently miss its resources (icon, sounds, version info).
if defined CI_MODE if not defined RESFILE goto :failed

echo Compiling src\ClientManager.cpp (x64, static runtime, UAC manifest) ...
cl.exe /nologo /O2 /MT /EHsc /utf-8 /W3 src\ClientManager.cpp %RESFILE% user32.lib gdi32.lib shell32.lib advapi32.lib winmm.lib /link /OUT:ClientManager.exe /SUBSYSTEM:WINDOWS /MACHINE:X64 /MANIFEST:EMBED /MANIFESTUAC:"level='requireAdministrator' uiAccess='false'"
set "BUILDRC=%ERRORLEVEL%"
del ClientManager.obj ClientManager.res >nul 2>&1
if not "%BUILDRC%"=="0" goto :failed

echo [Success] ClientManager.exe build complete.
if defined CI_MODE exit /b 0
:: Un-freeze the game in case the old tool was killed in the middle of a CPU-limit cycle
ClientManager.exe /resume
pause
exit /b 0

:novs
echo [Error] Visual Studio 2022 C++ build tools (Desktop development with C++) not found!
if not defined CI_MODE pause
exit /b 1

:failed
echo [Error] Build failed! Please send the error lines above.
if not defined CI_MODE pause
exit /b 1
