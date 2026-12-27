@echo off
rem Launch Quake III Arena (ioquake3) from this repo on Windows.
rem   play.bat                      open the game; our server is under Multiplayer
rem   play.bat join                 go straight into the match on our server
rem   play.bat join slagworks       the same for our Slag Works server
rem   play.bat join zerohour        the same for our Zero Hour server
rem   play.bat join zerog           the same for our Zero G server
rem   play.bat join gravemoon       the same for our Grave Moon server
rem   play.bat join broadside       the same for our Broadside server
rem   play.bat join ADDRESS         the same for another server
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
set "MODARG=+set fs_game shatteredvoid"
rem The addresses of our servers, one for each mod, are in live\
set "SERVER="
if exist live\server.txt set /p "SERVER=" < live\server.txt
set "SLAGSERVER="
if exist live\server-slagworks.txt set /p "SLAGSERVER=" < live\server-slagworks.txt
set "ZEROSERVER="
if exist live\server-zerohour.txt set /p "ZEROSERVER=" < live\server-zerohour.txt
set "GRAVSERVER="
if exist live\server-zerog.txt set /p "GRAVSERVER=" < live\server-zerog.txt
set "MOONSERVER="
if exist live\server-gravemoon.txt set /p "MOONSERVER=" < live\server-gravemoon.txt
set "SHIPSERVER="
if exist live\server-broadside.txt set /p "SHIPSERVER=" < live\server-broadside.txt
set "JOIN="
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

rem "join ADDRESS": another server than ours
:join
shift
set "JOIN=yes"
set "FIRST=%~1"
if not defined FIRST goto afterjoin
if "%FIRST:~0,1%"=="+" goto afterjoin
if /i "%FIRST%"=="slagworks" goto afterjoin
if /i "%FIRST%"=="zerohour" goto afterjoin
if /i "%FIRST%"=="zerog" goto afterjoin
if /i "%FIRST%"=="gravemoon" goto afterjoin
if /i "%FIRST%"=="broadside" goto afterjoin
set "SERVER=%FIRST%"
shift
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
rem The mod Shattered Void used to be called minimods: take your keys and settings along,
rem and the map, which isn't in git
if not exist home\shatteredvoid mkdir home\shatteredvoid
if exist home\minimods\q3config.cfg (
    move /y home\minimods\q3config.cfg home\shatteredvoid\ >nul
    echo Minimods is now called Shattered Void. Your settings came along.
)
for %%D in (home mods) do for %%F in (%%D\minimods\shattered_void*.pk3) do if not exist "home\shatteredvoid\%%~nxF" move "%%F" home\shatteredvoid\ >nul
rem When you join someone, the game downloads their version of the mod into home\.
rem Copies there win over the ones in mods\, so keep only the newest: a download
rem stays until "git pull" (or you) put something newer in mods\. The others are
rem moved to home\MOD\old-downloads\.
rem (Later downloads of X.pk3 are called X.12ab34cd.pk3.)
for /d %%M in (mods\*) do for /f "delims=" %%P in ('dir /b /a-d "home\%%~nxM\*.pk3" 2^>nul') do for %%N in ("%%~nP") do call :tidy "%%~nxM" "%%~nN"

rem Picking a map in the menu can change to another mod of ours. Those have settings of
rem their own: the first time they get your keys, name and screen size from shatteredvoid. And
rem they get a copy of shattered_void.pk3, which lists that map in their menu too (and has the
rem cut-up player models for the gore).
for %%M in (slagworks zerohour zerog gravemoon broadside) do if exist mods\%%M call :ourmod %%M

rem Get mod files from the host when you join, and hand them out when you host.
rem sv_dlRate is the speed limit in KB/s for everyone together (the game's own
rem default is 100; it can't do more than about 1000 per player).
rem (ui_browserMaster 0: Multiplayer opens with the servers at home, not the internet)
set "DLARGS=+set ui_browserMaster 0 +set cl_allowDownload 1 +set sv_allowDownload 1 +set sv_dlRate 100000"

rem The servers' newest files, now and while you play (live\helper.ps1), so they can
rem update the mod in the middle of a match. (Of all of them: you can go from one to another.)
if /i "%MODARG%"=="+set fs_game shatteredvoid" goto helpers
if /i "%MODARG%"=="+set fs_game slagworks" goto helpers
if /i "%MODARG%"=="+set fs_game zerohour" goto helpers
if /i "%MODARG%"=="+set fs_game zerog" goto helpers
if /i "%MODARG%"=="+set fs_game gravemoon" goto helpers
if /i "%MODARG%"=="+set fs_game broadside" goto helpers
goto start
:helpers
set "HELPER=powershell -NoProfile -ExecutionPolicy Bypass -File live\helper.ps1"
if not defined SERVER goto slaghelper
%HELPER% once "%SERVER%"
if "%ERRORLEVEL%"=="1" (
    echo Can't reach the server right now. You can still play without it.
    goto helper
)
if defined JOIN if /i "%MODARG%"=="+set fs_game shatteredvoid" set "JOINARG=+connect %SERVER%"
:helper
start "" /min %HELPER% loop "%SERVER%"
:slaghelper
if not defined SLAGSERVER goto zerohelper
%HELPER% once "%SLAGSERVER%" -Mod slagworks
if "%ERRORLEVEL%"=="1" (
    echo Can't reach the Slag Works server right now. You can still play without it.
    goto slagloop
)
if defined JOIN if /i "%MODARG%"=="+set fs_game slagworks" set "JOINARG=+connect %SLAGSERVER%"
:slagloop
start "" /min %HELPER% loop "%SLAGSERVER%" -Mod slagworks
:zerohelper
if not defined ZEROSERVER goto gravhelper
%HELPER% once "%ZEROSERVER%" -Mod zerohour
if "%ERRORLEVEL%"=="1" (
    echo Can't reach the Zero Hour server right now. You can still play without it.
    goto zeroloop
)
if defined JOIN if /i "%MODARG%"=="+set fs_game zerohour" set "JOINARG=+connect %ZEROSERVER%"
:zeroloop
start "" /min %HELPER% loop "%ZEROSERVER%" -Mod zerohour
:gravhelper
if not defined GRAVSERVER goto moonhelper
%HELPER% once "%GRAVSERVER%" -Mod zerog
if "%ERRORLEVEL%"=="1" (
    echo Can't reach the Zero G server right now. You can still play without it.
    goto gravloop
)
if defined JOIN if /i "%MODARG%"=="+set fs_game zerog" set "JOINARG=+connect %GRAVSERVER%"
:gravloop
start "" /min %HELPER% loop "%GRAVSERVER%" -Mod zerog
:moonhelper
if not defined MOONSERVER goto shiphelper
%HELPER% once "%MOONSERVER%" -Mod gravemoon
if "%ERRORLEVEL%"=="1" (
    echo Can't reach the Grave Moon server right now. You can still play without it.
    goto moonloop
)
if defined JOIN if /i "%MODARG%"=="+set fs_game gravemoon" set "JOINARG=+connect %MOONSERVER%"
:moonloop
start "" /min %HELPER% loop "%MOONSERVER%" -Mod gravemoon
:shiphelper
if not defined SHIPSERVER goto start
%HELPER% once "%SHIPSERVER%" -Mod broadside
if "%ERRORLEVEL%"=="1" (
    echo Can't reach the Broadside server right now. You can still play without it.
    goto shiploop
)
if defined JOIN if /i "%MODARG%"=="+set fs_game broadside" set "JOINARG=+connect %SHIPSERVER%"
:shiploop
start "" /min %HELPER% loop "%SHIPSERVER%" -Mod broadside

:start
rem fs_steampath is the engine's extra search path; we point it at mods\ so the
rem game finds your mods there (and lists them in the Mods menu).
start "" "game\ioquake3.x86_64.exe" +set fs_basepath "%~dp0game" +set fs_homepath "%~dp0home" +set fs_steampath "%~dp0mods" +set com_hunkmegs 512 %DLARGS% %MODARG% %JOINARG%%ARGS%
exit /b 0

rem :ourmod MOD - its settings and its copy of shattered_void.pk3 (xcopy /d: only if newer)
:ourmod
if not exist home\%1 mkdir home\%1
if not exist home\%1\q3config.cfg if exist home\shatteredvoid\q3config.cfg copy home\shatteredvoid\q3config.cfg home\%1\ >nul
for %%D in (mods home) do if exist %%D\shatteredvoid\shattered_void.pk3 xcopy /d /y %%D\shatteredvoid\shattered_void.pk3 home\%1\ >nul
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
