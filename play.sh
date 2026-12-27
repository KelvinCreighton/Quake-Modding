#!/usr/bin/env bash
# Launch Quake III Arena (ioquake3) from this repo on Linux.
#   ./play.sh                      open the game; our server is under Multiplayer
#   ./play.sh join                 go straight into the match on our server
#   ./play.sh join slagworks       the same for our Slag Works server
#   ./play.sh join zerohour        the same for our Zero Hour server
#   ./play.sh join zerog           the same for our Zero G server
#   ./play.sh join gravemoon       the same for our Grave Moon server
#   ./play.sh join broadside       the same for our Broadside server
#   ./play.sh join ADDRESS         the same for another server
#   ./play.sh baseq3               play normal Quake 3 (no mod)
#   ./play.sh example              play the mod in mods/example
#   ./play.sh example +map q3dm17  extra arguments are passed to the game
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
REPO="$PWD"
PAK0="game/baseq3/pak0.pk3"

# pak0.pk3 is the retail game data and is not stored in git (see README).
# If it's missing, try to copy it from a Steam / GOG / old install.
if [ ! -f "$PAK0" ]; then
    for dir in \
        "$HOME/.steam/steam/steamapps/common/Quake 3 Arena/baseq3" \
        "$HOME/.local/share/Steam/steamapps/common/Quake 3 Arena/baseq3" \
        "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common/Quake 3 Arena/baseq3" \
        "$HOME/GOG Games/Quake III Arena/baseq3" \
        "$HOME/.q3a/baseq3"; do
        if [ -f "$dir/pak0.pk3" ]; then
            echo "Copying pak0.pk3 from: $dir"
            cp "$dir/pak0.pk3" "$PAK0"
            break
        fi
    done
fi
if [ ! -f "$PAK0" ]; then
    echo "ERROR: $REPO/$PAK0 is missing."
    echo "Copy pak0.pk3 from your own copy of Quake III Arena (Steam/GOG/CD) into:"
    echo "    $REPO/game/baseq3/"
    exit 1
fi

if ldd ./game/ioquake3.x86_64 2>/dev/null | grep -q 'libSDL2.*not found'; then
    echo "ERROR: SDL2 is not installed. Install it with:"
    echo "    sudo apt install libsdl2-2.0-0      (Debian/Ubuntu)"
    echo "    sudo dnf install SDL2               (Fedora)"
    echo "    sudo pacman -S sdl2                 (Arch)"
    exit 1
fi

# The addresses of our servers, one for each mod, are in live/
SERVER="$(head -1 live/server.txt 2>/dev/null | tr -d '\r' || true)"
server_of() {           # server_of MOD: its address, if there is one
    head -1 "live/server-$1.txt" 2>/dev/null | tr -d '\r' || true
}
START_MOD=shatteredvoid
JOIN=no
JOIN_ARGS=()
if [ "${1:-}" = join ]; then
    shift
    JOIN=yes
    if [ "${1:-}" = slagworks ] || [ "${1:-}" = zerohour ] || [ "${1:-}" = zerog ] || [ "${1:-}" = gravemoon ] || [ "${1:-}" = broadside ]; then
        START_MOD="$1"
        shift
    elif [ $# -gt 0 ] && [[ "$1" != +* ]]; then
        SERVER="$1"
        shift
    fi
fi

# Optional first argument: name of a mod folder in mods/, or baseq3 for no mod
MOD_ARGS=(+set fs_game $START_MOD)
if [ "${1:-}" = baseq3 ]; then
    MOD_ARGS=()
    shift
elif [ $# -gt 0 ] && [[ "$1" != +* ]]; then
    if [ ! -d "mods/$1" ]; then
        echo "ERROR: no mod named '$1'. Mods in mods/:"
        ls -1 mods | grep -v '\.md$' | sed 's/^/    /'
        exit 1
    fi
    MOD_ARGS=(+set fs_game "$1")
    shift
fi

# Keep configs, screenshots and logs inside the repo (home/, ignored by git)
mkdir -p home
# The mod Shattered Void used to be called minimods: take your keys and settings along,
# and the map, which isn't in git
if [ -f home/minimods/q3config.cfg ]; then
    mkdir -p home/shatteredvoid
    mv -f home/minimods/q3config.cfg home/shatteredvoid/
    echo "Minimods is now called Shattered Void. Your settings came along."
fi
for file in home/minimods/shattered_void*.pk3 mods/minimods/shattered_void.pk3; do
    if [ -f "$file" ]; then
        mkdir -p home/shatteredvoid
        mv -n "$file" home/shatteredvoid/
    fi
done
# When you join someone, the game downloads their version of the mod into home/.
# Copies there win over the ones in mods/, so keep only the newest: a download
# stays until "git pull" (or you) put something newer in mods/. The others are
# moved to home/<mod>/old-downloads/.
set_aside() {
    mkdir -p "$1/old-downloads"
    mv -f "$1/$2" "$1/old-downloads/"
    echo "Set aside an older download: $1/$2 (now in $1/old-downloads/)"
}
for dir in mods/*/; do
    mod="$(basename "$dir")"
    for file in "home/$mod"/*.pk3; do
        # later downloads of X.pk3 are called X.<8 letters and digits>.pk3
        name="$(basename "$file" .pk3)"
        if [[ "$name" =~ ^(.+)\.[0-9a-f]{8}$ ]]; then name="${BASH_REMATCH[1]}"; fi
        first="home/$mod/$name.pk3"
        newest=""
        for file in "$first" "home/$mod/$name".????????.pk3; do
            if [ -f "$file" ] && { [ -z "$newest" ] || [ "$file" -nt "$newest" ]; }; then newest="$file"; fi
        done
        for file in "$first" "home/$mod/$name".????????.pk3; do
            if [ -f "$file" ] && [ "$file" != "$newest" ]; then set_aside "home/$mod" "$(basename "$file")"; fi
        done
        if [ -z "$newest" ]; then continue; fi
        if [ "$newest" != "$first" ]; then mv -f "$newest" "$first"; fi
        if [ "mods/$mod/$name.pk3" -nt "$first" ]; then set_aside "home/$mod" "$name.pk3"; fi
    done
done

# Picking a map in the menu can change to another mod of ours. Those have settings of
# their own: the first time they get your keys, name and screen size from shatteredvoid. And
# they get a copy of shattered_void.pk3, which lists that map in their menu too (and has the
# cut-up player models for the gore).
for mod in slagworks zerohour zerog gravemoon broadside; do
    if [ ! -d mods/$mod ]; then continue; fi
    mkdir -p home/$mod
    if [ ! -f home/$mod/q3config.cfg ] && [ -f home/shatteredvoid/q3config.cfg ]; then
        cp home/shatteredvoid/q3config.cfg home/$mod/
    fi
    for file in mods/shatteredvoid/shattered_void.pk3 home/shatteredvoid/shattered_void.pk3; do
        if [ "$file" -nt home/$mod/shattered_void.pk3 ]; then cp -p "$file" home/$mod/; fi
    done
done

# Get mod files from the host when you join, and hand them out when you host.
# sv_dlRate is the speed limit in KB/s for everyone together (the game's own
# default is 100; it can't do more than about 1000 per player).
# (ui_browserMaster 0: Multiplayer opens with the servers at home, not the internet)
# (com_hunkmegs: memory for the game. Hosting Broadside yourself needs more than the normal 128)
DOWNLOAD_ARGS=(+set com_hunkmegs 512 +set ui_browserMaster 0 +set cl_allowDownload 1 +set sv_allowDownload 1 +set sv_dlRate 100000)

# The servers' newest files, now and while you play (live/helper.sh), so they can
# update the mod in the middle of a match. (Of all of them: you can go from one to another.)
MOD="${MOD_ARGS[2]:-}"
if [ "$MOD" = shatteredvoid ] || [ "$MOD" = slagworks ] || [ "$MOD" = zerohour ] || [ "$MOD" = zerog ] || [ "$MOD" = gravemoon ] || [ "$MOD" = broadside ]; then
    declare -A PIDS=() ADDRESSES=()
    ADDRESSES[shatteredvoid]="$SERVER"
    for mod in slagworks zerohour zerog gravemoon broadside; do ADDRESSES[$mod]="$(server_of $mod)"; done
    for mod in shatteredvoid slagworks zerohour zerog gravemoon broadside; do
        if [ -n "${ADDRESSES[$mod]}" ]; then
            live/helper.sh once "${ADDRESSES[$mod]}" $mod & PIDS[$mod]=$!
        fi
    done
    status=0
    for mod in "${!PIDS[@]}"; do
        result=0
        wait "${PIDS[$mod]}" || result=$?
        if [ $mod = "$MOD" ]; then status=$result; fi
    done
    if [ $status = 1 ]; then
        echo "Can't reach the server right now. You can still play without it."
    elif [ "$JOIN" = yes ] && [ -n "${ADDRESSES[$MOD]}" ]; then
        JOIN_ARGS=(+connect "${ADDRESSES[$MOD]}")
    fi
    for mod in "${!PIDS[@]}"; do
        log=home/helper-$mod.log
        if [ $mod = shatteredvoid ]; then log=home/helper.log; fi
        live/helper.sh $$ "${ADDRESSES[$mod]}" $mod > $log 2>&1 &
    done
fi

# fs_steampath is the engine's extra search path; we point it at mods/ so the
# game finds your mods there (and lists them in the Mods menu).
exec ./game/ioquake3.x86_64 \
    +set fs_basepath "$REPO/game" \
    +set fs_homepath "$REPO/home" \
    +set fs_steampath "$REPO/mods" \
    "${DOWNLOAD_ARGS[@]}" "${MOD_ARGS[@]}" "${JOIN_ARGS[@]}" "$@"
