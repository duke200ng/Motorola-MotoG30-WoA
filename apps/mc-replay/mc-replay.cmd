@echo off
set "T=%TEMP%\mc-replay"
if not exist "%T%" mkdir "%T%"
copy /y "%~dp0mc-replay.exe" "%T%" >nul
copy /y "%~dp0replay.dat" "%T%" >nul
"%T%\mc-replay.exe" "data=%T%\replay.dat" "out=%T%"
if not exist "%~dp0result" mkdir "%~dp0result"
copy /y "%T%\mc-replay.txt" "%~dp0result" >nul
copy /y "%T%\*.bmp" "%~dp0result" >nul
echo Log and pictures copied to the share.
pause
