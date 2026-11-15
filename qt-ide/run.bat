@echo off
rem Launch the built desktop IDE (Qt DLLs are deployed next to the exe).
start "" "%~dp0build\WeiStudio.exe" %*
