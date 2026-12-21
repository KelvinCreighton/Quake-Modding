#!/usr/bin/env bash
# Build the minimods mod: compile the game code (QVMs) and the maps in
# src/maps/, and pack them, together with everything in src/minimods/, into
# mods/minimods/minimods.pk3.
# QVMs run on both Linux and Windows, so building on Linux is enough.
#   ./src/build.sh          build
#   ./src/build.sh clean    delete build output first
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
SRC="$PWD/ioq3"
OUT="$PWD/../mods/minimods/minimods.pk3"

if [ "${1:-}" = clean ]; then
    rm -rf "$SRC/build"
fi

make -C "$SRC" -j"$(nproc)" \
    BUILD_CLIENT=0 BUILD_SERVER=0 BUILD_GAME_SO=0 BUILD_GAME_QVM=1 \
    BUILD_MISSIONPACK=0 BUILD_AUTOUPDATER=0 \
    2>&1 | grep -E 'code/(game|cgame|q3_ui|qcommon)/.*(error|warning)|Q3ASM' || true

VM=$(ls -d "$SRC"/build/release-*/baseq3/vm)
STAGE="$SRC/build/minimods-stage"
rm -rf "$STAGE" && mkdir -p "$STAGE/vm"
for f in qagame cgame; do
    [ -f "$VM/$f.qvm" ] || { echo "BUILD FAILED: $f.qvm missing"; exit 1; }
    cp "$VM/$f.qvm" "$STAGE/vm/"
done

# Maps: each src/maps/NAME.py writes NAME.map, which q3map2 compiles to
# maps/NAME.bsp (+ NAME.aas so bots can play it). Only rebuilt when the
# script or the shader file changed.
MAPS="$SRC/build/maps"
mkdir -p "$MAPS" "$STAGE/maps" "$STAGE/levelshots"
for py in "$PWD"/maps/*.py; do
    [ -e "$py" ] || continue
    name=$(basename "$py" .py)
    if [ ! -f "$MAPS/$name.aas" ] || [ "$py" -nt "$MAPS/$name.aas" ] \
            || [ "$PWD/minimods/scripts/minimods.shader" -nt "$MAPS/$name.aas" ]; then
        "$PWD/tools/get-map-tools.sh"
        BIN="$PWD/tools/netradiant/usr/bin"
        # q3map2 looks for textures in baseq3 and in the mod's source folder
        mkdir -p "$MAPS/fs"
        ln -sfn "$PWD/../game/baseq3" "$MAPS/fs/baseq3"
        ln -sfn "$PWD/minimods" "$MAPS/fs/minimods"
        Q=("$BIN/q3map2.x86_64" -game quake3 -fs_basepath "$MAPS/fs" -fs_game minimods)
        echo "Compiling map $name (log: src/ioq3/build/maps/$name.log)"
        python3 -I "$py" "$MAPS/$name.map" "$MAPS/$name.tga" > "$MAPS/$name.log"
        {
            "${Q[@]}" -meta "$MAPS/$name.map"
            "${Q[@]}" -vis -saveprt "$MAPS/$name.map"
            "${Q[@]}" -light -fast -patchshadows -samples 2 -bounce 2 "$MAPS/$name.map"
            (cd "$MAPS" && "$BIN/mbspc.x86_64" -forcesidesvisible -bsp2aas "$name.bsp")
        } >> "$MAPS/$name.log" 2>&1 || { echo "MAP BUILD FAILED, see the log"; exit 1; }
        if grep -q 'leaked' "$MAPS/$name.log"; then echo "MAP $name LEAKS, see the log"; exit 1; fi
    fi
    cp "$MAPS/$name.bsp" "$MAPS/$name.aas" "$STAGE/maps/"
    cp "$MAPS/$name.tga" "$STAGE/levelshots/"
done

echo "Packing mods/minimods/minimods.pk3:"
python3 -I "$PWD/pack.py" "$OUT" "$PWD/minimods" "$STAGE"
