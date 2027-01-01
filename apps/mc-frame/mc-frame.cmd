@echo off
set "T=%TEMP%\mc-frame"
if not exist "%T%" mkdir "%T%"
copy /y "%~dp0mc-frame.exe" "%T%" >nul
copy /y "%~dp0frame.dat" "%T%" >nul
"%T%\mc-frame.exe" "data=%T%\frame.dat" "out=%T%"
if not exist "%~dp0result" mkdir "%~dp0result"
copy /y "%T%\mc-frame.txt" "%~dp0result" >nul
copy /y "%T%\*.bmp" "%~dp0result" >nul
echo Log and pictures copied to the share.
pause
