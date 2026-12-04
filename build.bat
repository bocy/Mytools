@echo off
setlocal
cd /d "%~dp0"
where gcc >nul 2>&1
if errorlevel 1 goto nogcc
where windres >nul 2>&1
if errorlevel 1 goto nogcc
if not exist dist mkdir dist
if not exist build mkdir build
echo Building dist\Mytools.exe
windres --codepage=65001 -O coff -i src\app.rc -o build\app.res
if errorlevel 1 goto fail
gcc -std=c11 -O2 -s -static -static-libgcc -municode -mwindows -DUNICODE -D_UNICODE -DWINVER=0x0601 -D_WIN32_WINNT=0x0601 -ffunction-sections -fdata-sections -Wl,--gc-sections -o dist\Mytools.exe src\main.c src\icon_raster.c src\icon_win.c src\json_format.c src\json_fold.c src\time_convert.c src\base64_util.c build\app.res -lcomctl32 -lgdi32 -luser32 -lkernel32 -lm
if errorlevel 1 goto fail
echo OK: dist\Mytools.exe
exit /b 0

:nogcc
echo gcc or windres was not found.
echo Open the "MSYS2 MinGW x64" terminal, then run:
echo   pacman -S --needed mingw-w64-x86_64-gcc
echo and run this script again from that terminal.
exit /b 1

:fail
echo Build failed.
exit /b 1
