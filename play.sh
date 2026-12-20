#!/usr/bin/env bash
# Launch Quake III Arena (ioquake3) from this repo on Linux.
# Any extra arguments are passed to the game, e.g.:  ./play.sh +map q3dm17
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

# Keep configs, screenshots and logs inside the repo (home/, ignored by git)
mkdir -p home
exec ./game/ioquake3.x86_64 +set fs_basepath "$REPO/game" +set fs_homepath "$REPO/home" "$@"
