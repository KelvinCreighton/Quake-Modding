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

# Full compiler output goes to src/ioq3/build/build.log; problems are shown.
mkdir -p "$SRC/build"
# make doesn't always notice a changed .h file (settings like SMOKE_TIME live
# there), so then compile all the game code again. It only takes seconds.
for qvm in "$SRC"/build/release-*/baseq3/vm/qagame.qvm; do
    if [ -f "$qvm" ] && [ -n "$(find "$SRC/code" -name '*.h' -newer "$qvm" -print -quit)" ]; then
        rm -rf "$(dirname "$(dirname "$qvm")")"
    fi
done
LOG="$SRC/build/build.log"
set +e
make -C "$SRC" -j"$(nproc)" \
    BUILD_CLIENT=0 BUILD_SERVER=0 BUILD_GAME_SO=0 BUILD_GAME_QVM=1 \
    BUILD_MISSIONPACK=0 BUILD_AUTOUPDATER=0 > "$LOG" 2>&1
MAKE_STATUS=$?
set -e
grep -E '^Q3ASM|code/(game|cgame|q3_ui|qcommon)/[^ ]*\.[ch]:[0-9]+|\.asm:[0-9]+|[Ee]rror' "$LOG" \
    | grep -vE '^ +-|Werror' | head -40 || true
if [ "$MAKE_STATUS" -ne 0 ]; then
    echo "BUILD FAILED (make exit $MAKE_STATUS). Full log: src/ioq3/build/build.log"
    exit 1
fi

VM=$(ls -d "$SRC"/build/release-*/baseq3/vm)
STAGE="$SRC/build/minimods-stage"
rm -rf "$STAGE" && mkdir -p "$STAGE/vm"
for f in qagame cgame ui; do
    [ -f "$VM/$f.qvm" ] || { echo "BUILD FAILED: $f.qvm missing. Full log: src/ioq3/build/build.log"; exit 1; }
    cp "$VM/$f.qvm" "$STAGE/vm/"
done

# Maps: each src/maps/NAME.py writes NAME.map, which q3map2 compiles to
# maps/NAME.bsp (+ NAME.aas so bots can play it). Only rebuilt when the
# script or the shader file changed. Maps made from id's maps (the_very_end_of_you)
# go in their own pk3 that is never committed (see src/maps/the_very_end_of_you.py).
MAPS="$SRC/build/maps"
LOCAL_STAGE="$SRC/build/local-stage"
LOCAL_MAPS="the_very_end_of_you"
rm -rf "$LOCAL_STAGE"
mkdir -p "$MAPS" "$STAGE/maps" "$STAGE/levelshots" "$LOCAL_STAGE/maps" "$LOCAL_STAGE/levelshots"
for py in "$PWD"/maps/*.py; do
    [ -e "$py" ] || continue
    name=$(basename "$py" .py)
    [ "$name" = breakable ] && continue         # not a map: used by the_very_end_of_you.py
    case " $LOCAL_MAPS " in *" $name "*)
        shot=jpg; dest="$LOCAL_STAGE"
        [ -f "$PWD/../game/baseq3/pak0.pk3" ] || { echo "Skipping $name: needs game/baseq3/pak0.pk3"; continue; } ;;
    *) shot=tga; dest="$STAGE" ;;
    esac
    # (Local maps don't use our shaders. Leave them alone when only those change:
    # a rebuilt map is never exactly the same file, and then everybody needs it again.)
    if [ ! -f "$MAPS/$name.aas" ] || [ "$py" -nt "$MAPS/$name.aas" ] \
            || { [ "$dest" = "$LOCAL_STAGE" ] && { [ "$PWD/maps/breakable.py" -nt "$MAPS/$name.aas" ] ||
                 [ "$PWD/tools/shatter.cpp" -nt "$MAPS/$name.aas" ]; }; } \
            || { [ "$dest" = "$STAGE" ] && [ "$PWD/minimods/scripts/minimods.shader" -nt "$MAPS/$name.aas" ]; }; then
        "$PWD/tools/get-map-tools.sh"
        BIN="$PWD/tools/netradiant/usr/bin"
        # q3map2 looks for textures in baseq3 and in the mod's source folder
        # (fs/minimods is a real folder: map scripts can write files there)
        [ -L "$MAPS/fs/minimods" ] && rm "$MAPS/fs/minimods"
        mkdir -p "$MAPS/fs/minimods"
        ln -sfn "$PWD/../game/baseq3" "$MAPS/fs/baseq3"
        for d in scripts textures; do ln -sfn "$PWD/minimods/$d" "$MAPS/fs/minimods/$d"; done
        Q=("$BIN/q3map2.x86_64" -game quake3 -fs_basepath "$MAPS/fs" -fs_game minimods)
        Q3MAP2="$BIN/q3map2.x86_64" Q3FS="$MAPS/fs" \
            python3 -I "$py" "$MAPS/$name.map" "$MAPS/$name.$shot" > "$MAPS/$name.log"
        # Navigation for the bots. A breakable map (src/maps/breakable.py) is only
        # sky for the compiler; the bots need the map in one piece, NAME_whole.
        # (The file says which .bsp it's for, bytes 8-11: take those from the real one.)
        navigation() {
            (cd "$MAPS" && "$BIN/mbspc.x86_64" -forcesidesvisible -bsp2aas "$name.bsp") || return 1
            [ -f "$MAPS/${name}_whole.map" ] || return 0
            cp "$MAPS/$name.aas" "$MAPS/$name.id"
            "${Q[@]}" -meta "$MAPS/${name}_whole.map" &&
            (cd "$MAPS" && "$BIN/mbspc.x86_64" -forcesidesvisible -bsp2aas "${name}_whole.bsp") &&
            cp "$MAPS/${name}_whole.aas" "$MAPS/$name.aas" &&
            dd if="$MAPS/$name.id" of="$MAPS/$name.aas" bs=1 skip=8 seek=8 count=4 conv=notrunc status=none
        }
        # What a breakable map falls apart into
        pieces() {
            [ -f "$MAPS/${name}_whole.map" ] || return 0
            rm -rf "$MAPS/break/$name"
            mkdir -p "$MAPS/break/$name"
            g++ -O2 -std=c++17 -o "$MAPS/shatter" "$PWD/tools/shatter.cpp" &&
            "$MAPS/shatter" "$MAPS/$name.bsp" "$MAPS/break/$name" &&
            cp "$MAPS/fs/minimods/models/$name/skull.dat" "$MAPS/break/$name/" &&
            python3 -I "$PWD/tools/make_break_shaders.py" "$name" "$MAPS/break/$name/names.txt" \
                "$PWD/../game/baseq3/pak0.pk3" "$PWD/minimods/scripts/minimods.shader" "$MAPS/break/$name.shader"
        }
        # If only items/spawn points etc. changed (not brushes or lights), just
        # swap the entity list into the old .bsp instead of a full compile.
        geo=$(python3 -I "$PWD/tools/geometry_hash.py" "$MAPS/$name.map")
        # (the lamps and so on are in .obj files that the map script writes)
        [ ! -d "$MAPS/fs/minimods/models/$name" ] || geo="$geo $(cat "$MAPS/fs/minimods/models/$name"/*.obj | sha256sum | cut -c1-16)"
        if [ -f "$MAPS/$name.bsp" ] && [ "$(cat "$MAPS/$name.geo" 2>/dev/null)" = "$geo" ]; then
            echo "Updating items in map $name (log: src/ioq3/build/maps/$name.log)"
            # (bot navigation is tied to the exact .bsp, so it's rebuilt too)
            { "${Q[@]}" -bsp -onlyents "$MAPS/$name.map" && navigation && pieces; } \
                >> "$MAPS/$name.log" 2>&1 || { echo "MAP BUILD FAILED, see the log"; exit 1; }
        else
        echo "Compiling map $name (log: src/ioq3/build/maps/$name.log)"
        # keep the last finished compile: maybe its slow vis step can be reused
        rm -f "$MAPS/$name.old.bsp" "$MAPS/$name.old.prt"
        if [ -f "$MAPS/$name.geo" ] && [ -f "$MAPS/$name.bsp" ] && [ -f "$MAPS/$name.prt" ]; then
            cp "$MAPS/$name.bsp" "$MAPS/$name.old.bsp"
            cp "$MAPS/$name.prt" "$MAPS/$name.old.prt"
        fi
        rm -f "$MAPS/$name.geo"
        {
            "${Q[@]}" -meta -flares "$MAPS/$name.map" &&
            { python3 -I "$PWD/tools/reuse_vis.py" "$MAPS/$name.old.bsp" "$MAPS/$name.old.prt" "$MAPS/$name.bsp" "$MAPS/$name.prt" ||
              "${Q[@]}" -vis -saveprt "$MAPS/$name.map"; } &&
            "${Q[@]}" -light -fast -patchshadows -samples 2 -bounce 2 "$MAPS/$name.map" &&
            navigation && pieces
        } >> "$MAPS/$name.log" 2>&1 || { echo "MAP BUILD FAILED, see the log"; exit 1; }
        if grep -q 'leaked' "$MAPS/$name.log"; then echo "MAP $name LEAKS, see the log"; exit 1; fi
        echo "$geo" > "$MAPS/$name.geo"
        fi
    fi
    cp "$MAPS/$name.bsp" "$MAPS/$name.aas" "$dest/maps/"
    cp "$MAPS/$name.$shot" "$dest/levelshots/"
    if [ -d "$MAPS/break/$name" ]; then
        mkdir -p "$dest/break" "$dest/scripts"
        cp -r "$MAPS/break/$name" "$dest/break/"
        cp "$MAPS/break/$name.shader" "$dest/scripts/break_$name.shader"
    fi
    [ -f "$PWD/maps/$name.arena" ] && mkdir -p "$dest/scripts" && cp "$PWD/maps/$name.arena" "$dest/scripts/"
done

# The player models cut into pieces for the gore. Made from id's models, so they
# go in the same local pk3.
if [ -f "$PWD/../game/baseq3/pak0.pk3" ]; then
    BODIES="$SRC/build/bodies"
    if [ ! -f "$BODIES/done" ] || [ "$PWD/tools/make_body_parts.py" -nt "$BODIES/done" ]; then
        echo "Cutting up the player models"
        rm -rf "$SRC/build/bodies"
        mkdir -p "$BODIES/models/bodies"
        python3 -I "$PWD/tools/make_body_parts.py" "$PWD/../game/baseq3" "$BODIES/models/bodies" > "$SRC/build/bodies.log" \
            || { echo "FAILED, see src/ioq3/build/bodies.log (it needs python3-numpy)"; exit 1; }
        touch "$BODIES/done"
    fi
    cp -r "$BODIES/models" "$LOCAL_STAGE/"
fi

if [ -n "$(ls "$LOCAL_STAGE/maps")" ]; then
    echo "Packing mods/minimods/the_very_end_of_you.pk3 (local only, not committed):"
    python3 -I "$PWD/pack.py" "$PWD/../mods/minimods/the_very_end_of_you.pk3" "$LOCAL_STAGE"
fi

echo "Packing mods/minimods/minimods.pk3:"
python3 -I "$PWD/pack.py" "$OUT" "$PWD/minimods" "$STAGE"
