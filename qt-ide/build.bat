@echo off
setlocal
chcp 65001 >nul
rem One-click build for Qt 6.10.1 (MinGW) installed on G:.
set QT_DIR=G:\Qt\6.10.1\mingw_64
set QT_BIN=%QT_DIR%\bin
set MINGW_BIN=G:\Qt\Tools\mingw1310_64\bin
set NINJA_BIN=G:\Qt\Tools\Ninja
set CMAKE_EXE=G:\Qt\Tools\CMake_64\bin\cmake.exe
set PATH=%QT_BIN%;%MINGW_BIN%;%NINJA_BIN%;%PATH%

if not exist "%CMAKE_EXE%" (
  echo [ERROR] CMake not found: %CMAKE_EXE%
  pause
  exit /b 1
)

echo Configuring Wei Studio...
"%CMAKE_EXE%" -S "%~dp0." -B "%~dp0build" -G Ninja ^
  -DCMAKE_PREFIX_PATH="%QT_DIR%" ^
  -DCMAKE_CXX_COMPILER="%MINGW_BIN%\g++.exe" ^
  -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 goto failed

echo Building...
"%CMAKE_EXE%" --build "%~dp0build" --parallel
if errorlevel 1 goto failed

echo Deploying Qt DLLs...
if exist "%QT_BIN%\windeployqt.exe" (
  "%QT_BIN%\windeployqt.exe" --no-translations "%~dp0build\WeiStudio.exe"
)

echo.
echo Done: %~dp0build\WeiStudio.exe
pause
exit /b 0

:failed
echo [ERROR] Build failed.
pause
exit /b 1
