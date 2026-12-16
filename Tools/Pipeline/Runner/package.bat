@echo off
rem PIP-01 (Pipeline studio, a game by Apoth/TP): packaged Win64 build of the slice, then a smoke run.
rem   sync + editor build (build.bat), then BuildCookRun into ..\packaged\Windows, then the packaged
rem   game plays the -ihshots tour into ..\shots-packaged and quits. Result: logs\package.result.txt
rem   (first line exit=N), log logs\package.log, summary logs\package-summary.json and package-history.csv.
rem   Optional logs\package.txt: one word, development (default) or shipping.
call "%~dp0_env.bat"
>"%LOGS%\package.result.txt" echo running
call "%~dp0build.bat"
findstr /c:"exit=0" "%LOGS%\build.result.txt" >nul || (>"%LOGS%\package.result.txt" echo exit=1 editor build failed, see build-errors.txt & exit /b 1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0package.ps1"
