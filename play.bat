@echo off
rem Launch Quake III Arena (ioquake3) from this repo on Windows.
rem Any extra arguments are passed to the game, e.g.:  play.bat +map q3dm17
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
rem Keep configs, screenshots and logs inside the repo (home\, ignored by git)
if not exist home mkdir home
start "" "game\ioquake3.x86_64.exe" +set fs_basepath "%~dp0game" +set fs_homepath "%~dp0home" %*
