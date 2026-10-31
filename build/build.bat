@echo off
rem Compile MicroRadio.exe depuis Windows (necessite MSYS2 dans C:\msys64).
cd /d "%~dp0.."
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
C:\msys64\usr\bin\bash.exe -lc "./build/build.sh"
