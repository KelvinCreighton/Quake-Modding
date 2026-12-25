@echo off
rem Launch Quake III Arena (ioquake3) from this repo on Windows.
rem   play.bat                      play the Minimods mod
rem   play.bat baseq3               play normal Quake 3 (no mod)
rem   play.bat example              play the mod in mods\example
rem   play.bat example +map q3dm17  extra arguments are passed to the game
setlocal
cd /d "%~dp0"
set "PAK0=game\baseq3\pak0.pk3"

rem pak0.pk3 is the retail game data and is not stored in git (see README).
rem If it's missing, try to copy it from a Steam / GOG install.
if exist "%PAK0%" goto run
for %%D in (
    "%ProgramFiles(x86)%\Steam\steamapps\common\Quake 3 Arena\baseq3"
    "%ProgramFiles%\Steam\steamapps\common\Quake 3 Arena\baseq3"
    "C:\GOG Games\Quake III Arena\baseq3"
    "C:\GOG Games\Quake III\baseq3"
    "%ProgramFiles(x86)%\GOG Galaxy\Games\Quake III Arena\baseq3"
) do (
    if not exist "%PAK0%" if exist "%%~D\pak0.pk3" (
        echo Copying pak0.pk3 from: %%~D
        copy "%%~D\pak0.pk3" "%PAK0%" >nul
    )
)
if exist "%PAK0%" goto run
echo ERROR: %~dp0%PAK0% is missing.
echo Copy pak0.pk3 from your own copy of Quake III Arena (Steam/GOG/CD) into:
echo     %~dp0game\baseq3\
pause
exit /b 1

:run
rem Optional first argument: name of a mod folder in mods\, or baseq3 for no mod
set "MODARG=+set fs_game minimods"
set "FIRST=%~1"
if not defined FIRST goto launch
if "%FIRST:~0,1%"=="+" goto launch
if /i "%FIRST%"=="baseq3" goto nomod
if not exist "mods\%FIRST%\" (
    echo ERROR: no mod named '%FIRST%'. Mods in mods\:
    dir /b /ad mods
    pause
    exit /b 1
)
set "MODARG=+set fs_game %FIRST%"
shift
goto launch

:nomod
set "MODARG="
shift

:launch
rem Rebuild the remaining arguments (shift does not update the all-arguments list)
set "ARGS="
:argloop
if "%~1"=="" goto argsdone
set ARGS=%ARGS% %1
shift
goto argloop
:argsdone

rem Keep configs, screenshots and logs inside the repo (home\, ignored by git)
if not exist home mkdir home
rem The game can download mod files into home\ when you join someone, and copies
rem there win over the ones in mods\. Set them aside, so that what "git pull" put
rem in mods\ is always what you play.
for /d %%M in (mods\*) do for %%P in ("%%M\*.pk3") do call :setaside "%%~nxM" "%%~nP"

rem fs_steampath is the engine's extra search path; we point it at mods\ so the
rem game finds your mods there (and lists them in the Mods menu).
start "" "game\ioquake3.x86_64.exe" +set fs_basepath "%~dp0game" +set fs_homepath "%~dp0home" +set fs_steampath "%~dp0mods" %MODARG%%ARGS%
exit /b 0

:setaside
for %%F in ("home\%~1\%~2.pk3" "home\%~1\%~2.*.pk3") do if exist "%%~F" (
    if not exist "home\%~1\old-downloads" mkdir "home\%~1\old-downloads"
    echo Moved an extra copy out of the way: %%~F
    move /y "%%~F" "home\%~1\old-downloads\" >nul
)
exit /b 0
