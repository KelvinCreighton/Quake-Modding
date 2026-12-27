#!/usr/bin/env bash
# Build the mods: compile the game code (QVMs) and the maps, and pack them.
#   shatteredvoid:   code src/ioq3, maps src/maps, the rest src/shatteredvoid
#               -> mods/shatteredvoid/shatteredvoid.pk3
#   slagworks:  code src/slagworks/code (and the gore of shatteredvoid),
#               maps src/slagworks/maps, the rest src/slagworks/mod
#               -> mods/slagworks/slagworks.pk3
#   zerohour:   the same in src/zerohour -> mods/zerohour/zerohour.pk3
#   zerog:      the same in src/zerog -> mods/zerog/zerog.pk3
#   gravemoon:  the same in src/gravemoon -> mods/gravemoon/gravemoon.pk3
# QVMs run on both Linux and Windows, so building on Linux is enough.
#   ./src/build.sh          build
#   ./src/build.sh clean    delete build output first
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
SRC="$PWD/ioq3"
OUT="$PWD/../mods/shatteredvoid/shatteredvoid.pk3"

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
STAGE="$SRC/build/shatteredvoid-stage"
rm -rf "$STAGE" && mkdir -p "$STAGE/vm"
for f in qagame cgame ui; do
    [ -f "$VM/$f.qvm" ] || { echo "BUILD FAILED: $f.qvm missing. Full log: src/ioq3/build/build.log"; exit 1; }
    cp "$VM/$f.qvm" "$STAGE/vm/"
done

# The same for the others. The code of those is a whole Quake 3 of its own
# (src/MOD/code instead of game/, cgame/ and q3_ui/) and a few files of shatteredvoid,
# put together in src/ioq3/build/MOD-src.
#   build_mod MOD "OWN CGAME FILES" "OWN GAME FILES" [SHARED CGAME FILES...]
build_mod() {
    local mod="$1" cg="$2" g="$3" d f qvm log
    local src="$SRC/build/$mod-src" stage="$SRC/build/$mod-stage" shared
    shift 3
    mkdir -p "$src/code"
    rsync -a --delete --exclude=/build --exclude=/code "$SRC/" "$src/"
    rsync -a --delete --exclude=/game --exclude=/cgame --exclude=/q3_ui "$SRC/code/" "$src/code/"
    for d in game cgame q3_ui; do
        shared=()
        [ $d = game ] && shared=("$SRC/code/game/g_live.c")
        [ $d = cgame ] && shared=("${@/#/$SRC/code/cgame/}")
        [ $d = q3_ui ] && shared=("$SRC/code/q3_ui/ui_modswitch.c")
        # (first the shared files: they aren't in src/MOD/code, so --delete would remove them)
        rsync -a --delete $(for f in "${shared[@]}"; do echo "--exclude=/$(basename "$f")"; done) \
            "$PWD/$mod/code/$d/" "$src/code/$d/"
        rsync -a "${shared[@]}" "$src/code/$d/"
    done
    for qvm in "$src"/build/release-*/$mod; do
        qvm="$qvm/vm/qagame.qvm"       # (not there: the last build failed halfway)
        if [ ! -f "$qvm" ] || [ -n "$(find "$src/code" -name '*.h' -newer "$qvm" -print -quit)" ]; then
            rm -rf "$(dirname "$(dirname "$qvm")")"
        fi
    done
    log="$SRC/build/build-$mod.log"
    if ! make -C "$src" -j"$(nproc)" BASEGAME=$mod MOD_CGOBJ="$cg" MOD_GOBJ="$g" \
        BUILD_CLIENT=0 BUILD_SERVER=0 BUILD_GAME_SO=0 BUILD_GAME_QVM=1 \
        BUILD_MISSIONPACK=0 BUILD_AUTOUPDATER=0 > "$log" 2>&1; then
        grep -E '\.[ch]:[0-9]+|\.asm:[0-9]+|[Ee]rror' "$log" | head -40 || true
        echo "BUILD FAILED ($mod). Full log: src/ioq3/build/build-$mod.log"
        exit 1
    fi
    rm -rf "$stage" && mkdir -p "$stage/vm" "$stage/maps" "$stage/levelshots" "$stage/scripts" "$stage/models"
    cp "$src"/build/release-*/$mod/vm/{qagame,cgame,ui}.qvm "$stage/vm/"
}
build_mod slagworks "cg_gore cg_smoke cg_slagguns" "g_foundry g_slagguns g_live" cg_gore.c cg_smoke.c
build_mod zerohour "cg_gore cg_clock" "g_clock g_clockguns g_live" cg_gore.c
build_mod zerog "cg_gore cg_zerog bg_gravity" "g_zerog g_gravguns g_gravbot g_live bg_gravity" cg_gore.c
build_mod gravemoon "cg_gore cg_undead" "g_zombie g_witchguns g_live" cg_gore.c
build_mod broadside "cg_gore cg_ships cg_deck cg_kraken cg_ghosts cg_crows cg_trident cg_cave cg_shore cg_mire bg_ships" "g_ships g_pirateguns g_deck g_shore g_mire g_voodoo g_kraken g_ghosts g_boarders g_crows g_shipbot g_live bg_ships" cg_gore.c

# Maps: each src/maps/NAME.py writes NAME.map, which q3map2 compiles to
# maps/NAME.bsp (+ NAME.aas so bots can play it). Only rebuilt when the
# script or the shader file changed. Maps made from id's maps (shattered_void)
# go in their own pk3 that is never committed (see src/maps/shattered_void.py).
MAPS="$SRC/build/maps"
LOCAL_STAGE="$SRC/build/local-stage"
LOCAL_MAPS="shattered_void"
rm -rf "$LOCAL_STAGE"
mkdir -p "$MAPS" "$STAGE/maps" "$STAGE/levelshots" "$LOCAL_STAGE/maps" "$LOCAL_STAGE/levelshots"
for py in "$PWD"/maps/*.py "$PWD"/slagworks/maps/*.py "$PWD"/zerohour/maps/*.py "$PWD"/zerog/maps/*.py "$PWD"/gravemoon/maps/*.py "$PWD"/broadside/maps/*.py; do
    [ -e "$py" ] || continue
    name=$(basename "$py" .py)
    [ "$name" = breakable ] && continue         # not a map: used by shattered_void.py
    mod=shatteredvoid; assets="$PWD/shatteredvoid"
    case "$py" in
    */slagworks/*) mod=slagworks; assets="$PWD/slagworks/mod" ;;
    */zerohour/*) mod=zerohour; assets="$PWD/zerohour/mod" ;;
    */zerog/*) mod=zerog; assets="$PWD/zerog/mod" ;;
    */gravemoon/*) mod=gravemoon; assets="$PWD/gravemoon/mod" ;;
    */broadside/*) mod=broadside; assets="$PWD/broadside/mod" ;;
    esac
    case " $LOCAL_MAPS " in *" $name "*)
        shot=jpg; dest="$LOCAL_STAGE"
        [ -f "$PWD/../game/baseq3/pak0.pk3" ] || { echo "Skipping $name: needs game/baseq3/pak0.pk3"; continue; } ;;
    *) shot=tga; dest="$STAGE"; [ $mod = shatteredvoid ] || dest="$SRC/build/$mod-stage" ;;
    esac
    # (Local maps don't use our shaders. Leave them alone when only those change:
    # a rebuilt map is never exactly the same file, and then everybody needs it again.)
    if [ ! -f "$MAPS/$name.aas" ] || [ "$py" -nt "$MAPS/$name.aas" ] \
            || { [ $mod = broadside ] && [ -n "$(find "$PWD/broadside/maps/lands" -name '*.py' -newer "$MAPS/$name.aas")" ]; } \
            || { [ "$dest" = "$LOCAL_STAGE" ] && { [ "$PWD/maps/breakable.py" -nt "$MAPS/$name.aas" ] ||
                 [ "$PWD/tools/shatter.cpp" -nt "$MAPS/$name.aas" ]; }; } \
            || { [ "$dest" != "$LOCAL_STAGE" ] && [ "$assets/scripts/$mod.shader" -nt "$MAPS/$name.aas" ]; }; then
        "$PWD/tools/get-map-tools.sh"
        BIN="$PWD/tools/netradiant/usr/bin"
        # q3map2 looks for textures in baseq3 and in the mod's source folder
        # (fs/shatteredvoid is a real folder: map scripts can write files there)
        [ -L "$MAPS/fs/shatteredvoid" ] && rm "$MAPS/fs/shatteredvoid"
        mkdir -p "$MAPS/fs/shatteredvoid" "$MAPS/fs/slagworks" "$MAPS/fs/zerohour" "$MAPS/fs/zerog" "$MAPS/fs/gravemoon" "$MAPS/fs/broadside"
        ln -sfn "$PWD/../game/baseq3" "$MAPS/fs/baseq3"
        for d in scripts textures env; do [ ! -d "$assets/$d" ] || ln -sfn "$assets/$d" "$MAPS/fs/$mod/$d"; done
        case $mod in gravemoon|broadside) ln -sfn "$assets/models" "$MAPS/fs/$mod/models" ;; esac     # skulls and toads that stand in the map
        Q=("$BIN/q3map2.x86_64" -game quake3 -fs_basepath "$MAPS/fs" -fs_game $mod)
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
            [ -d "$MAPS/fs/shatteredvoid/models/$name" ] || return 0
            rm -rf "$MAPS/break/$name"
            mkdir -p "$MAPS/break/$name"
            g++ -O2 -std=c++17 -o "$MAPS/shatter" "$PWD/tools/shatter.cpp" &&
            "$MAPS/shatter" "$MAPS/$name.bsp" "$MAPS/break/$name" &&
            cp "$MAPS/fs/shatteredvoid/models/$name/skull.dat" "$MAPS/break/$name/" &&
            python3 -I "$PWD/tools/make_break_shaders.py" "$name" "$MAPS/break/$name/names.txt" \
                "$PWD/../game/baseq3/pak0.pk3" "$PWD/shatteredvoid/scripts/shatteredvoid.shader" "$MAPS/break/$name.shader"
        }
        # If only items/spawn points etc. changed (not brushes or lights), just
        # swap the entity list into the old .bsp instead of a full compile.
        bounce=2; [ $mod != broadside ] || bounce=0     # (so many small faces: hours)
        geo=$(python3 -I "$PWD/tools/geometry_hash.py" "$MAPS/$name.map")
        # (the lamps and so on are in .obj files that the map script writes)
        [ ! -d "$MAPS/fs/shatteredvoid/models/$name" ] || geo="$geo $(cat "$MAPS/fs/shatteredvoid/models/$name"/*.obj | sha256sum | cut -c1-16)"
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
            "${Q[@]}" -light -fast -patchshadows -samples 2 -bounce $bounce "$MAPS/$name.map" &&
            navigation && pieces
        } >> "$MAPS/$name.log" 2>&1 || { echo "MAP BUILD FAILED, see the log"; exit 1; }
        if grep -q 'leaked' "$MAPS/$name.log"; then echo "MAP $name LEAKS, see the log"; exit 1; fi
        echo "$geo" > "$MAPS/$name.geo"
        fi
    fi
    cp "$MAPS/$name.bsp" "$MAPS/$name.aas" "$dest/maps/"
    # (a photo next to the map script: also when only that changed)
    [ ! -f "${py%.py}.$shot" ] || cp "${py%.py}.$shot" "$MAPS/$name.$shot"
    cp "$MAPS/$name.$shot" "$dest/levelshots/"
    if [ -d "$MAPS/break/$name" ]; then
        mkdir -p "$dest/break" "$dest/scripts"
        cp -r "$MAPS/break/$name" "$dest/break/"
        cp "$MAPS/break/$name.shader" "$dest/scripts/break_$name.shader"
    fi
    arena="${py%.py}.arena"
    [ -f "$arena" ] && mkdir -p "$dest/scripts" && cp "$arena" "$dest/scripts/"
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
    echo "Packing mods/shatteredvoid/shattered_void.pk3 (local only, not committed):"
    python3 -I "$PWD/pack.py" "$PWD/../mods/shatteredvoid/shattered_void.pk3" "$LOCAL_STAGE"
fi

# Each mod lists the maps of the others in its menu too; picking one of those
# switches to that mod (q3_ui/ui_modswitch.c). (shattered_void isn't in the public
# files, so play.sh gives the other mods a copy of shattered_void.pk3.)
mkdir -p "$STAGE/scripts"
for mod in slagworks zerohour zerog gravemoon broadside; do
    for arena in "$PWD"/$mod/maps/*.arena; do
        name=$(basename "$arena" .arena)
        for other in shatteredvoid slagworks zerohour zerog gravemoon broadside; do
            [ $other = $mod ] && continue
            cp "$arena" "$SRC/build/$other-stage/scripts/"
            cp "$SRC/build/$mod-stage/levelshots/$name.tga" "$SRC/build/$other-stage/levelshots/"
        done
    done
done
for mod in slagworks zerohour zerog gravemoon broadside; do
    # The gore of these is the one of shatteredvoid
    cp -r "$PWD/shatteredvoid/models/gore" "$SRC/build/$mod-stage/models/"
    cp "$PWD/shatteredvoid/scripts/shatteredvoid.shader" "$SRC/build/$mod-stage/scripts/"
    if [ $mod != slagworks ]; then
        mkdir -p "$SRC/build/$mod-stage/sound/slagworks"
        cp "$PWD/slagworks/mod/sound/slagworks/squish.wav" "$SRC/build/$mod-stage/sound/slagworks/"
    fi
    echo "Packing mods/$mod/$mod.pk3:"
    python3 -I "$PWD/pack.py" "$PWD/../mods/$mod/$mod.pk3" "$PWD/$mod/mod" "$SRC/build/$mod-stage"
done
echo "Packing mods/shatteredvoid/shatteredvoid.pk3:"
python3 -I "$PWD/pack.py" "$OUT" "$PWD/shatteredvoid" "$STAGE"
