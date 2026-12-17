@echo off
rem PIP-13 (It's History, a game by Apoth/TP): why did the PC restart? Reads the Windows System event log
rem (no admin, changes nothing) into logs\reboots.txt. Light step: steps.txt  whyreboot=light
call "%~dp0_env.bat"
set "RES=%LOGS%\whyreboot.result.txt"
if not "%IH_RESULT%"=="" set "RES=%IH_RESULT%"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0whyreboot.ps1" -Hours 48 > "%LOGS%\whyreboot.txt" 2>&1
set "RC=%ERRORLEVEL%"
set /p V=<"%LOGS%\whyreboot.txt"
>"%RES%" echo exit=%RC% %V%
exit /b %RC%
