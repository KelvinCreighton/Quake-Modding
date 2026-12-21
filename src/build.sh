#!/usr/bin/env bash
# Build the minimods mod: compile the game code (QVMs) and pack it, together
# with everything in src/minimods/, into mods/minimods/minimods.pk3.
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

echo "Packing mods/minimods/minimods.pk3:"
python3 -I "$PWD/pack.py" "$OUT" "$PWD/minimods" "$STAGE"
