@echo off
rem PIP-09 (It's History, a game by Apoth/TP): re-run package_report.py on the last `package` output without
rem packaging again, e.g. to add the cooked-vs-source table. Writes logs\package-summary.json and
rem logs\package_report.txt; never touches package.result.txt or package-history.csv.
call "%~dp0_env.bat"
set "RES=%LOGS%\package_report.result.txt"
if not "%IH_RESULT%"=="" set "RES=%IH_RESULT%"
set "PY=%UEROOT%\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
"%PY%" "%~dp0package_report.py" --log "%LOGS%\package.log" --smoke-log "%LOGS%\package-smoke.log" --archive "%OUT%\packaged" --shots "%OUT%\shots-packaged" --content "%PROJDIR%\Content" --cooked "%PROJDIR%\Saved\Cooked\Windows\ItsHistory\Content" --json "%LOGS%\package-summary.json" >"%LOGS%\package_report.txt" 2>&1
set "RC=%ERRORLEVEL%"
>"%RES%" echo exit=%RC%
exit /b %RC%
