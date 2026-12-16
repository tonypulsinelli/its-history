@echo off
rem OPS-13 / PIP-09 (It's History, a game by Apoth/TP): publish the last good `package` output as the
rem first playable. Copies ..\packaged\Windows to ..\builds\FirstPlayable (mirrored, old copy replaced)
rem and writes HOW-TO-PLAY.txt beside the exe from tools\how_to_play_launch.txt plus Gameplay's
rem controls in logs\how_to_play_controls.txt (optional). Never starts the game. Result: logs\publish_playable.result.txt
call "%~dp0_env.bat"
set "RES=%LOGS%\publish_playable.result.txt"
if not "%IH_RESULT%"=="" set "RES=%IH_RESULT%"
>"%RES%" echo running
findstr /b /c:"exit=0" "%LOGS%\package.result.txt" >nul || (>"%RES%" echo exit=1 last package did not pass, nothing published & exit /b 1)
set "SRC=%OUT%\packaged\Windows"
set "DST=%OUT%\builds\FirstPlayable"
if not exist "%SRC%\ItsHistory.exe" (>"%RES%" echo exit=1 no %SRC%\ItsHistory.exe & exit /b 1)
if not exist "%OUT%\builds" mkdir "%OUT%\builds"
robocopy "%SRC%" "%DST%" /MIR /NFL /NDL /NP /R:2 /W:2 >"%LOGS%\publish_playable.log"
if %ERRORLEVEL% GEQ 8 (>"%RES%" echo exit=1 robocopy failed %ERRORLEVEL%, see publish_playable.log & exit /b 1)
set "HTP=%DST%\HOW-TO-PLAY.txt"
type "%~dp0how_to_play_launch.txt" >"%HTP%"
if exist "%LOGS%\how_to_play_controls.txt" (
  >>"%HTP%" echo.
  type "%LOGS%\how_to_play_controls.txt" >>"%HTP%"
)
>>"%HTP%" echo.
for /f "usebackq delims=" %%L in ("%LOGS%\package.result.txt") do (>>"%HTP%" echo Build: %%L& goto :stamped)
:stamped
>"%RES%" echo exit=0 published to %DST%
exit /b 0
