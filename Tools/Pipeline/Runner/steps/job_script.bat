@echo off
rem PIP-07 shared step (It's History, a game by Apoth/TP): run the editor Python scripts listed in
rem logs\scripts\%IH_JOB%.txt (one name per line) with a commandlet editor, WITHOUT syncing: queue an
rem exclusive sync/unpack job first. Safe to overlap other shared jobs (one job per studio).
rem steps.txt: job_script=shared,30   Logs: logs\jobs\%IH_JOB%\script-<name>.log   Verdict: %IH_RESULT%
call "%~dp0_env.bat"
if "%IH_JOB%"=="" (echo exit=2 IH_JOB not set, run me from the v3 queue & exit /b 2)
set "JL=%LOGS%\jobs\%IH_JOB%"
if not exist "%JL%" mkdir "%JL%"
if "%IH_RESULT%"=="" set "IH_RESULT=%JL%\job_script.result.txt"
set "LIST=%LOGS%\scripts\%IH_JOB%.txt"
if not exist "%LIST%" (>"%IH_RESULT%" echo exit=1 missing logs\scripts\%IH_JOB%.txt& exit /b 1)
rem Studio scripts that honour ITH_RUNNER_OUT copy their reports here (per job).
set "ITH_RUNNER_OUT=%JL%"
set "UECMD=%UEROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "FAILED=0"
>"%JL%\job_script.detail.txt" echo running
for /f "usebackq delims=" %%n in ("%LIST%") do call :one "%%n"
>"%IH_RESULT%" echo exit=%FAILED%
type "%JL%\job_script.detail.txt" >>"%IH_RESULT%"
exit /b %FAILED%

:one
set "N=%~1"
echo %N%| findstr /r "^[A-Za-z0-9_-][A-Za-z0-9_-]*$" >nul || (echo refused %N%>>"%JL%\job_script.detail.txt" & exit /b 0)
if not exist "%PROJDIR%\Scripts\%N%.py" (echo missing %N%>>"%JL%\job_script.detail.txt" & set "FAILED=1" & exit /b 0)
"%UECMD%" "%PROJ%" -run=pythonscript -script="%PROJDIR%\Scripts\%N%.py" %IH_UE_LIMITS% -unattended -nosplash -nop4 -abslog="%JL%\script-%N%.log"
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" set "FAILED=1"
>>"%JL%\job_script.detail.txt" echo %N% exit=%RC%
exit /b 0
