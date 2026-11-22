@echo off
setlocal
rem BlockFlow 1.0.0 uninstaller
set "DEST=%ProgramFiles%\BlockFlow"
if "%ProgramFiles(x86)%"=="" set "DEST=%ProgramFiles%\BlockFlow"

echo Uninstalling BlockFlow 1.0.0 ...

set "SMSTART=%ProgramData%\Microsoft\Windows\Start Menu\Programs"
if exist "%SMSTART%\BlockFlow" rmdir /S /Q "%SMSTART%\BlockFlow" >nul 2>&1
if exist "%Public%\Desktop\BlockFlow.lnk" del /q "%Public%\Desktop\BlockFlow.lnk" >nul 2>&1
reg delete "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\BlockFlow" /f >nul 2>&1

rem Schedule deletion of our own directory after this script exits.
set "CLEAN=%TEMP%\bf_cleanup_%RANDOM%.bat"
> "%CLEAN%" echo @echo off
>>"%CLEAN%" echo timeout /t 2 /nobreak ^>nul
>>"%CLEAN%" echo rmdir /S /Q "%DEST%" 2^>nul
>>"%CLEAN%" echo del /q "%%~f0" 2^>nul
start /b cmd /c "%CLEAN%"

echo BlockFlow has been uninstalled.
exit /b 0
