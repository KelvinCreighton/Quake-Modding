#!/usr/bin/env bash
# Download the map compiler (q3map2) and bot navigation builder (mbspc) from
# NetRadiant-custom into src/tools/netradiant/ (not committed). Linux only;
# needs curl and 7z (Debian/Ubuntu: sudo apt install curl 7zip).
# src/build.sh runs this for you the first time it needs to build a map.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
VER=20260114
SHA=f48f6f1d0db2b910ef9cb5dc5d8a722852510f3c5c278dc17615c0466b8a7a3d
URL=https://github.com/Garux/netradiant-custom/releases/download/$VER/netradiant-custom-$VER-linux-x86_64.7z
DEST="$PWD/netradiant"

[ -x "$DEST/usr/bin/q3map2.x86_64" ] && exit 0
command -v 7z >/dev/null || { echo "Need 7z to unpack the map tools: sudo apt install 7zip"; exit 1; }
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT
echo "Downloading NetRadiant-custom $VER (map tools, ~40 MB)..."
curl -fL --progress-bar -o "$TMP/nrc.7z" "$URL"
echo "$SHA  $TMP/nrc.7z" | sha256sum -c --quiet
(cd "$TMP" && 7z x -y nrc.7z >/dev/null && chmod +x NetRadiant-Custom-x86_64.AppImage \
    && ./NetRadiant-Custom-x86_64.AppImage --appimage-extract >/dev/null)
rm -rf "$DEST" && mv "$TMP/squashfs-root" "$DEST"
echo "Map tools installed in src/tools/netradiant/"
