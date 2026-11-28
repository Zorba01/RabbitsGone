@echo off
rem Turns your own copy of the game into games\<game ID>.wrd, which RabbitsGone.exe plays.
rem Drag a disc image onto this file, or run it and pick one.
setlocal
cd /d "%~dp0"
set "PATH=%MSYS2_ROOT%\clang64\bin;C:\msys64\clang64\bin;%PATH%"
where python >nul 2>nul || (echo Python 3 isn't installed. See README.txt. & pause & exit /b 1)
if not exist "%MSYS2_ROOT%\clang64\bin\clang.exe" if not exist "C:\msys64\clang64\bin\clang.exe" (
  echo MSYS2 with its CLANG64 tools isn't installed. See README.txt.
  pause & exit /b 1
)
set "DISC=%~1"
if "%DISC%"=="" for /f "usebackq delims=" %%F in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Pick Disc.ps1"`) do set "DISC=%%F"
if "%DISC%"=="" (echo No disc image chosen. & pause & exit /b 1)
python recomp\tools\add_game.py "%DISC%"
if errorlevel 1 (echo. & echo Adding the game failed; see the messages above. & pause & exit /b 1)
echo.
echo Done. Start RabbitsGone.exe to play.
pause
