@echo off
setlocal
where libgtk-4-1.dll >nul 2>&1
if errorlevel 1 set "PATH=C:\msys64\ucrt64\bin;%PATH%"
"%~dp0check-module-gui.exe"
exit /b %errorlevel%
