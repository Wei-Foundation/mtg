@echo off
chcp 65001 >nul
title Wei Studio - Wei 语言 IDE
cd /d "%~dp0.."
node -v >nul 2>nul
if errorlevel 1 (
  echo [错误] 未检测到 Node.js，请先安装 Node.js 18 或更高版本。
  pause
  exit /b 1
)
echo 正在启动 Wei Studio，浏览器将自动打开 http://127.0.0.1:7788
echo 关闭此窗口即可停止服务。
node "%~dp0server.js"
pause
