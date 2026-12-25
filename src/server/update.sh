#!/usr/bin/env bash
# Puts the mod as it's built right now (mods/minimods/) on the shared server,
# and switches to it during the match.
#   ./src/server/update.sh [HOST]          HOST is an ssh name, u1 if left out
#   ./src/server/update.sh HOST status     who's playing?
# Ends with DONE, or with FAILED and the reason; then the old version plays on.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/../.."
HOST="${1:-u1}"
if [ "${2:-}" = status ]; then exec ssh "$HOST" python3 -B /srv/quake/bin/quake_server.py status; fi

FILES=(minimods.pk3 zz-t6copy.pk3)
for f in "${FILES[@]}"; do
    [ -f "mods/minimods/$f" ] || { echo "FAILED: mods/minimods/$f is missing (run ./src/build.sh)"; exit 1; }
done
VERSION="$(date +%Y%m%d-%H%M%S)-$(cd mods/minimods && cat "${FILES[@]}" | sha256sum | cut -c1-6)"
DIR="/srv/quake/versions/$VERSION"
tar c -C mods/minimods "${FILES[@]}" | ssh "$HOST" "set -e; umask 022
    mkdir -p $DIR.part/minimods; tar x --no-same-owner -C $DIR.part/minimods; chmod -R a+rX $DIR.part; mv $DIR.part $DIR"
sent=$(cd mods/minimods && sha256sum "${FILES[@]}")
there=$(ssh "$HOST" "cd $DIR/minimods && sha256sum ${FILES[*]}")
[ "$sent" = "$there" ] || { echo "FAILED: the files didn't arrive on $HOST in one piece"; exit 1; }

if [ "${2:-}" = --first ]; then
    ssh "$HOST" "ln -sfn $DIR /srv/quake/state/current; chown -h quake:quake /srv/quake/state/current"
    exit 0
fi
ssh "$HOST" python3 -B /srv/quake/bin/quake_server.py update "$VERSION"
