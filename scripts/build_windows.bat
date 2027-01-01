@echo off
setlocal
cd /d "%~dp0\.."
if not exist dist mkdir dist

where gcc >nul 2>nul
if %ERRORLEVEL%==0 (
  gcc -O2 -std=c11 -municode -mwindows -o dist\HasbroBattleshipAdvisor.exe native\winmain.c native\engine.c -lm -lgdi32 -luser32 -lcomctl32
  if %ERRORLEVEL%==0 (
    echo 已生成 dist\HasbroBattleshipAdvisor.exe
    exit /b 0
  )
)

where x86_64-w64-mingw32-gcc >nul 2>nul
if %ERRORLEVEL%==0 (
  x86_64-w64-mingw32-gcc -O2 -std=c11 -municode -mwindows -o dist\HasbroBattleshipAdvisor.exe native\winmain.c native\engine.c -lm -lgdi32 -luser32 -lcomctl32
  if %ERRORLEVEL%==0 (
    echo 已生成 dist\HasbroBattleshipAdvisor.exe
    exit /b 0
  )
)

echo 未找到 gcc / MinGW-w64。请先安装 MinGW-w64，再重新运行本脚本。
exit /b 1
