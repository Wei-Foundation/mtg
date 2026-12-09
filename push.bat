@echo off
REM ===================================================================
REM  push.bat - one-click commit + push for Wei-Foundation/mtg
REM
REM  Usage:  push "commit message"   stage all, commit, push
REM          push                    push only; refuses if tree is dirty
REM
REM  Two rules this file must keep following:
REM  1) ASCII only + CRLF endings. cmd.exe reads .bat with the OEM
REM     code page (936/GBK); UTF-8 Chinese text inside gets garbled and
REM     can even be parsed as a command name.
REM  2) Never call "bash". In cmd that word resolves to the WSL stub
REM     C:\Windows\System32\bash.exe, not to Git Bash.
REM ===================================================================
setlocal enabledelayedexpansion
cd /d "%~dp0"

REM --- remember the current code page, switch to UTF-8 for CJK args ---
set "OLDCP="
for /f "tokens=2 delims=:" %%c in ('chcp') do set "OLDCP=%%c"
if defined OLDCP set "OLDCP=!OLDCP: =!"
chcp 65001 >nul 2>&1

if /i "%~1"=="-h"     goto :usage
if /i "%~1"=="--help" goto :usage

where git >nul 2>&1
if errorlevel 1 (
    echo [ERROR] git not found in PATH.
    goto :fail
)

set "REMOTE="
for /f "delims=" %%u in ('git remote get-url origin 2^>nul') do set "REMOTE=%%u"
if not defined REMOTE (
    echo [ERROR] git remote "origin" is not configured.
    goto :fail
)

set "BRANCH="
for /f "delims=" %%b in ('git symbolic-ref --short HEAD 2^>nul') do set "BRANCH=%%b"
if not defined BRANCH (
    echo [ERROR] HEAD is detached, check out a branch first.
    goto :fail
)

set "DIRTY="
for /f "delims=" %%s in ('git status --porcelain') do set "DIRTY=1"

if defined DIRTY (
    if "%~1"=="" (
        echo [ERROR] working tree has uncommitted changes.
        echo         give a message:  push "your message"
        echo.
        git status --short
        goto :fail
    )
    echo [1/2] staging and committing ...
    git add -A
    if errorlevel 1 goto :fail
    git commit -m %*
    if errorlevel 1 goto :fail
) else (
    echo [1/2] working tree clean, nothing to commit.
    if not "%~1"=="" echo       message ignored ^(nothing to commit^)
)

REM fastgithub hijacks github.com:443; proxy env vars would break it
set "HTTP_PROXY="
set "HTTPS_PROXY="
set "http_proxy="
set "https_proxy="
set "ALL_PROXY="
set "all_proxy="

echo [2/2] pushing %BRANCH% to %REMOTE% ...
git -c http.sslVerify=false -c http.lowSpeedLimit=0 -c http.lowSpeedTime=600 push origin %BRANCH%
if errorlevel 1 (
    echo.
    echo [ERROR] push failed. Start fastgithub first, then retry.
    goto :fail
)

echo.
echo done:
git log --oneline -1
if defined OLDCP chcp %OLDCP% >nul 2>&1
endlocal
exit /b 0

:usage
echo usage:
echo   push "commit message"   stage all + commit + push
echo   push                    push only, refuses when tree is dirty
if defined OLDCP chcp %OLDCP% >nul 2>&1
endlocal
exit /b 0

:fail
if defined OLDCP chcp %OLDCP% >nul 2>&1
endlocal
exit /b 1
