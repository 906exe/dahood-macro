@echo off
setlocal
cd /d "%~dp0"
set "PAUSE_FLAG="
if /i not "%~1"=="--no-pause" set "PAUSE_FLAG=1"
where g++ >nul 2>nul
if errorlevel 1 goto :nogxx
where windres >nul 2>nul
if errorlevel 1 goto :nores
windres src\app.rc -O coff -o src\app_res.o
if errorlevel 1 goto :fail
g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -DUNICODE -D_UNICODE -municode -mwindows -static -static-libgcc -static-libstdc++ -o "DaHoodMacro.exe" src\macro_core.cpp src\macro_engine.cpp src\config_io.cpp src\win_input.cpp src\app_win32.cpp src\app_res.o -luser32 -lgdi32
if errorlevel 1 goto :fail
echo OK : DaHoodMacro.exe
if defined PAUSE_FLAG pause
exit /b 0
:nogxx
echo g++ introuvable dans le PATH.
if defined PAUSE_FLAG pause
exit /b 1
:nores
echo windres introuvable dans le PATH.
if defined PAUSE_FLAG pause
exit /b 1
:fail
echo Echec de la compilation.
if defined PAUSE_FLAG pause
exit /b 1
