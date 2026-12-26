@echo off
setlocal
cd /d "%~dp0"
rem Signs the built program and collects the files for a GitHub Release (see make_release.ps1).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0make_release.ps1" %*
pause
