@echo off
rem PIP-12 nightly (It's History, a game by Apoth/TP): package (build + cook + packaged shot tour + shot diff
rem against the last package + budgets), then Slice's pkgsmoke if installed, then STATUS.md's Pipeline section.
rem Queued once a day by ih_loop's tools\schedule.txt, e.g.:  03:30-06:00 5 pipeline-nightly nightly
rem caps.txt: nightly=330. Exclusive (it builds). Tree label for the report: first line of logs\tree.txt.
call "%~dp0_env.bat"
set "NRES=%LOGS%\nightly.result.txt"
if not "%IH_RESULT%"=="" set "NRES=%IH_RESULT%"
rem The sub-steps must write their own result files, not this step's.
set "IH_RESULT="
>"%NRES%" echo running
if exist "%LOGS%\pkgsmoke.result.txt" del /q "%LOGS%\pkgsmoke.result.txt"
call "%~dp0package.bat"
set "RC=1"
findstr /b /c:"exit=0" "%LOGS%\package.result.txt" >nul && set "RC=0"
if "%RC%"=="0" if exist "%~dp0pkgsmoke.bat" (
  call "%~dp0pkgsmoke.bat"
  findstr /b /c:"exit=0" "%LOGS%\pkgsmoke.result.txt" >nul || set "RC=1"
)
set "TREE=runner tree (C:\ItsHistory)"
if exist "%LOGS%\tree.txt" set /p TREE=<"%LOGS%\tree.txt"
set "PY=%UEROOT%\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
"%PY%" "%~dp0nightly_status.py" --logs "%LOGS%" --status "%OUT%\STATUS.md" --tree "%TREE%" >"%LOGS%\nightly_status.txt" 2>&1
if "%RC%"=="0" (>"%NRES%" echo exit=0 nightly passed, see STATUS.md) else (>"%NRES%" echo exit=1 nightly failed, see STATUS.md)
exit /b %RC%
