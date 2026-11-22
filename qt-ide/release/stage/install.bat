@echo off
setlocal
rem BlockFlow 1.0.0 installer - runs after IExpress extracts the payload to a temp dir.
rem %~dp0 is the extraction folder containing BlockFlow.exe and all runtime files.

set "APPVER=1.0.0"
set "APPNAME=BlockFlow"
set "DEST=%ProgramFiles%\BlockFlow"
if "%ProgramFiles(x86)%"=="" set "DEST=%ProgramFiles%\BlockFlow"

echo Installing BlockFlow %APPVER% to %DEST% ...

if not exist "%DEST%" mkdir "%DEST%" 2>nul
if not exist "%DEST%" (
  echo Failed to create install directory: %DEST%
  echo Please run this installer as Administrator.
  exit /b 1
)

rem Copy the entire self-contained payload (xcopy /E /I /Y /Q /H)
xcopy "%~dp0*" "%DEST%\" /E /I /Y /Q /H >nul
if errorlevel 1 (
  echo Copy failed. Please run as Administrator.
  exit /b 1
)

rem Start Menu shortcut
set "SMSTART=%ProgramData%\Microsoft\Windows\Start Menu\Programs"
if exist "%SMSTART%" (
  if not exist "%SMSTART%\BlockFlow" mkdir "%SMSTART%\BlockFlow" 2>nul
  call :mklink "%SMSTART%\BlockFlow\BlockFlow.lnk" "%DEST%\BlockFlow.exe" "BlockFlow 1.0.0 - Wei/MTG IDE"
  call :mklink "%SMSTART%\BlockFlow\Uninstall BlockFlow.lnk" "%DEST%\uninstall.bat" "Uninstall BlockFlow 1.0.0"
)

rem Desktop shortcut (all users)
set "DESKTOP=%Public%\Desktop"
if exist "%DESKTOP%" (
  call :mklink "%DESKTOP%\BlockFlow.lnk" "%DEST%\BlockFlow.exe" "BlockFlow 1.0.0"
)

rem Register uninstall entry
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\BlockFlow" /v DisplayName /t REG_SZ /d "BlockFlow 1.0.0 (正式版)" /f >nul
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\BlockFlow" /v DisplayVersion /t REG_SZ /d "1.0.0" /f >nul
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\BlockFlow" /v Publisher /t REG_SZ /d "BlockFlow" /f >nul
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\BlockFlow" /v InstallLocation /t REG_SZ /d "%DEST%" /f >nul
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\BlockFlow" /v UninstallString /t REG_SZ /d "\"%DEST%\uninstall.bat\"" /f >nul

echo.
echo BlockFlow 1.0.0 installed successfully to:
echo   %DEST%
echo.
exit /b 0

:mklink
set "LNK=%~1"
set "TARGET=%~2"
set "DESC=%~3"
set "VBS=%TEMP%\bf_link_%RANDOM%.vbs"
> "%VBS%" echo Set ws = WScript.CreateObject("WScript.Shell")
>>"%VBS%" echo Set sc = ws.CreateShortcut("%LNK%")
>>"%VBS%" echo sc.TargetPath = "%TARGET%"
>>"%VBS%" echo sc.Description = "%DESC%"
>>"%VBS%" echo sc.WorkingDirectory = "%~dp2"
>>"%VBS%" echo sc.Save
cscript //nologo "%VBS%" >nul 2>&1
del /q "%VBS%" >nul 2>&1
exit /b 0
