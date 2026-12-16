@echo off
rem PIP-07 shared step (It's History, a game by Apoth/TP): the slice's -ihshots tour in a standalone game,
rem pictures into ..\shots\%IH_JOB%, WITHOUT syncing or building (queue those as exclusive jobs first).
rem Optional extra game arguments (e.g. -ihwearproof -ihwearkind=...) in logs\jobs\%IH_JOB%\shots-args.txt.
rem steps.txt: job_shots=shared,10   Log: logs\jobs\%IH_JOB%\ih-shots.log   Verdict: %IH_RESULT%
call "%~dp0_env.bat"
if "%IH_JOB%"=="" (echo exit=2 IH_JOB not set, run me from the v3 queue & exit /b 2)
set "JL=%LOGS%\jobs\%IH_JOB%"
if not exist "%JL%" mkdir "%JL%"
if "%IH_RESULT%"=="" set "IH_RESULT=%JL%\job_shots.result.txt"
set "SHOTS=%OUT%\shots\%IH_JOB%"
if not exist "%SHOTS%" mkdir "%SHOTS%"
set "EXTRA="
if exist "%JL%\shots-args.txt" set /p EXTRA=<"%JL%\shots-args.txt"
"%UE%" "%PROJ%" -game -windowed -ResX=1920 -ResY=1080 -ihshots -ihshotsdir="%SHOTS%" %EXTRA% %IH_UE_LIMITS% -unattended -nosplash -abslog="%JL%\ih-shots.log"
set "RC=%ERRORLEVEL%"
>"%IH_RESULT%" echo exit=%RC%
exit /b %RC%
