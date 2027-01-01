@echo off
set "T=%TEMP%\mc-frame-x64"
if not exist "%T%" mkdir "%T%"
copy /y "%~dp0mc-frame-x64.exe" "%T%" >nul
copy /y "%~dp0frame.dat" "%T%" >nul
"%T%\mc-frame-x64.exe" "data=%T%\frame.dat" "out=%T%"
if not exist "%~dp0result-x64" mkdir "%~dp0result-x64"
copy /y "%T%\mc-frame.txt" "%~dp0result-x64" >nul
copy /y "%T%\*.bmp" "%~dp0result-x64" >nul
echo Log and pictures copied to the share.
pause
