@echo off
setlocal
cd /d "%~dp0\.."
if not exist dist mkdir dist

set "CC="
where gcc >nul 2>nul
if %ERRORLEVEL%==0 set "CC=gcc"
if not defined CC (
  where x86_64-w64-mingw32-gcc >nul 2>nul
  if %ERRORLEVEL%==0 set "CC=x86_64-w64-mingw32-gcc"
)
if not defined CC (
  echo 未找到 gcc / MinGW-w64。请先安装 MinGW-w64，再重新运行本脚本。
  exit /b 1
)

set "WINDRES=windres"
where windres >nul 2>nul
if %ERRORLEVEL% neq 0 set "WINDRES=x86_64-w64-mingw32-windres"

%CC% -O2 -std=c11 -DHBA_BUILD -shared -o dist\hba_algorithm.dll native\engine.c native\advisor.c native\algorithm.def -lm
if %ERRORLEVEL% neq 0 exit /b 1
%CC% -O2 -std=c11 -DHBA_STATIC -municode -mwindows -o dist\HasbroBattleshipAdvisor.exe native\winmain.c native\algorithm_loader.c -lgdi32 -luser32 -lcomctl32 -lm
if %ERRORLEVEL% neq 0 exit /b 1

if not exist native\payload mkdir native\payload
copy /Y dist\HasbroBattleshipAdvisor.exe native\payload\HasbroBattleshipAdvisor.exe >nul
copy /Y dist\hba_algorithm.dll native\payload\hba_algorithm.dll >nul
%WINDRES% native\setup.rc -O coff -o native\setup_res.o
if %ERRORLEVEL% neq 0 exit /b 1
%CC% -O2 -std=c11 -municode -mwindows -o dist\HasbroBattleshipAdvisor-Setup.exe native\setup.c native\setup_res.o -lgdi32 -luser32 -lshell32 -lole32 -luuid
if %ERRORLEVEL% neq 0 exit /b 1

echo 已生成 dist\HasbroBattleshipAdvisor.exe
echo 已生成 dist\hba_algorithm.dll
echo 已生成 dist\HasbroBattleshipAdvisor-Setup.exe
exit /b 0
