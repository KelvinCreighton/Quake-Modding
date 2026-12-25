#!/usr/bin/env bash
# Launch Quake III Arena (ioquake3) from this repo on Linux.
#   ./play.sh                      play the Minimods mod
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

# Optional first argument: name of a mod folder in mods/, or baseq3 for no mod
MOD_ARGS=(+set fs_game minimods)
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
# The game can download mod files into home/ when you join someone, and copies
# there win over the ones in mods/. Set them aside, so that what "git pull" put
# in mods/ is always what you play.
for pk3 in mods/*/*.pk3; do
    [ -f "$pk3" ] || continue
    mod="$(basename "$(dirname "$pk3")")"
    name="$(basename "$pk3" .pk3)"
    for old in "home/$mod/$name.pk3" "home/$mod/$name".*.pk3; do
        [ -f "$old" ] || continue
        mkdir -p "home/$mod/old-downloads"
        mv -f "$old" "home/$mod/old-downloads/"
        echo "Moved an extra copy out of the way: $old (now in home/$mod/old-downloads/)"
    done
done

# fs_steampath is the engine's extra search path; we point it at mods/ so the
# game finds your mods there (and lists them in the Mods menu).
exec ./game/ioquake3.x86_64 \
    +set fs_basepath "$REPO/game" \
    +set fs_homepath "$REPO/home" \
    +set fs_steampath "$REPO/mods" \
    "${MOD_ARGS[@]}" "$@"
