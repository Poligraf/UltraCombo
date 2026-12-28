@echo off
rem Makes the Pandory DX files of Killer Instinct 1 and 2 from your own game files in the "roms" folder. See README.txt.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0builder\windows.ps1" %*
echo.
pause
