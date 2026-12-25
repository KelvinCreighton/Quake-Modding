@echo off
rem Launch Quake III Arena (ioquake3) from this repo on Windows.
rem   play.bat                      play the Minimods mod
rem   play.bat join                 join our server (asks for its address once)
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
set "JOINARG="
if /i "%~1"=="join" goto join
:afterjoin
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

rem "join": go straight to the server. Its address and password are asked once and
rem kept in home\join.txt ("join ADDRESS" asks again).
:join
shift
set "ADDRESS=%~1"
if defined ADDRESS if "%ADDRESS:~0,1%"=="+" set "ADDRESS="
if defined ADDRESS shift
if not defined ADDRESS if exist home\join.txt goto joinknown
if not defined ADDRESS set /p "ADDRESS=Address of the server: "
set /p "PASSWORD=Password of the server: "
if not exist home mkdir home
>home\join.txt echo(%ADDRESS%
>>home\join.txt echo(%PASSWORD%
:joinknown
set "JOINARG=yes"
goto afterjoin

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
rem When you join someone, the game downloads their version of the mod into home\.
rem Copies there win over the ones in mods\, so keep only the newest: a download
rem stays until "git pull" (or you) put something newer in mods\. The others are
rem moved to home\MOD\old-downloads\.
rem (Later downloads of X.pk3 are called X.12ab34cd.pk3.)
for /d %%M in (mods\*) do for /f "delims=" %%P in ('dir /b /a-d "home\%%~nxM\*.pk3" 2^>nul') do for %%N in ("%%~nP") do call :tidy "%%~nxM" "%%~nN"

rem Get mod files from the host when you join, and hand them out when you host.
rem sv_dlRate is the speed limit in KB/s for everyone together (the game's own
rem default is 100; it can't do more than about 1000 per player).
set "DLARGS=+set cl_allowDownload 1 +set sv_allowDownload 1 +set sv_dlRate 100000"

rem Once you've used "join": the server's newest files, now and while you play
rem (live\helper.ps1), so it can update the mod in the middle of a match.
if not exist home\join.txt goto start
if not "%MODARG%"=="+set fs_game minimods" goto start
(set /p "ADDRESS=" & set /p "PASSWORD=") < home\join.txt
set "HELPER=powershell -NoProfile -ExecutionPolicy Bypass -File live\helper.ps1"
if defined JOINARG (
    %HELPER% once
    set "JOINARG=+connect %ADDRESS%"
)
set "JOINARG=+set password %PASSWORD% %JOINARG%"
start "" /min %HELPER% loop

:start
rem fs_steampath is the engine's extra search path; we point it at mods\ so the
rem game finds your mods there (and lists them in the Mods menu).
start "" "game\ioquake3.x86_64.exe" +set fs_basepath "%~dp0game" +set fs_homepath "%~dp0home" +set fs_steampath "%~dp0mods" %DLARGS% %MODARG% %JOINARG%%ARGS%
exit /b 0

rem :tidy MOD NAME - keep the newest download of NAME.pk3, if mods\ has nothing newer
:tidy
set "NEWEST="
for /f "delims=" %%F in ('dir /b /a-d /o-d "home\%~1\%~2.*pk3" 2^>nul') do if defined NEWEST (call :setaside "%~1" "%%F") else set "NEWEST=%%F"
if not defined NEWEST exit /b 0
if /i not "%NEWEST%"=="%~2.pk3" ren "home\%~1\%NEWEST%" "%~2.pk3"
if not exist "mods\%~1\%~2.pk3" exit /b 0
rem xcopy /d /l only lists the file if the one in mods\ is newer (it copies nothing)
xcopy /d /l /y "mods\%~1\%~2.pk3" "home\%~1\" 2>nul | find /i "%~2.pk3" >nul && call :setaside "%~1" "%~2.pk3"
exit /b 0

:setaside
if not exist "home\%~1\old-downloads" mkdir "home\%~1\old-downloads"
move /y "home\%~1\%~2" "home\%~1\old-downloads\" >nul
echo Set aside an older download: home\%~1\%~2
exit /b 0
