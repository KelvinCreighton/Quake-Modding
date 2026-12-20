@echo off
rem Launch Quake III Arena (ioquake3) from this repo on Windows.
rem   play.bat                      play normal Quake 3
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
rem Optional first argument: name of a mod folder in mods\
set "MODARG="
set "FIRST=%~1"
if not defined FIRST goto launch
if "%FIRST:~0,1%"=="+" goto launch
if not exist "mods\%FIRST%\" (
    echo ERROR: no mod named '%FIRST%'. Mods in mods\:
    dir /b /ad mods
    pause
    exit /b 1
)
set "MODARG=+set fs_game %FIRST%"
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
rem fs_steampath is the engine's extra search path; we point it at mods\ so the
rem game reads your mods straight from there. sv_pure 0 lets it load loose
rem (un-zipped) files, so you can edit a mod without packing it into a .pk3.
start "" "game\ioquake3.x86_64.exe" +set fs_basepath "%~dp0game" +set fs_homepath "%~dp0home" +set fs_steampath "%~dp0mods" +set sv_pure 0 %MODARG%%ARGS%
