@echo off
REM 一键提交并推送（转调 Git Bash 的 push.sh）
REM 用法：push.bat "提交说明"   或   push.bat
cd /d "%~dp0"
bash push.sh %*
