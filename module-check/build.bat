@echo off
setlocal
where gcc.exe >nul 2>&1
if errorlevel 1 (
    if not exist "C:\msys64\ucrt64\bin\gcc.exe" (
        echo GCC not found. Add the GCC bin directory to PATH. 1>&2
        exit /b 1
    )
    set "PATH=C:\msys64\ucrt64\bin;%PATH%"
)
set "flags=-std=c11 -Wall -Wextra -Wpedantic -O2 -fexec-charset=UTF-8"
gcc %flags% "%~dp0check-module.c" "%~dp0diagnostics.c" -o "%~dp0check-module.exe" -lm
if errorlevel 1 exit /b 1
if /i "%~1"=="cli" exit /b 0
pkg-config --exists gtk4
if errorlevel 1 (
    echo GTK4 or pkg-config missing. See README.md. 1>&2
    exit /b 1
)
for /f "delims=" %%F in ('pkg-config --cflags --libs gtk4') do set "gtk_flags=%%F"
gcc %flags% "%~dp0gui.c" "%~dp0views.c" "%~dp0diagnostics.c" -o "%~dp0check-module-gui.exe" %gtk_flags% -mwindows -lm
exit /b %errorlevel%
