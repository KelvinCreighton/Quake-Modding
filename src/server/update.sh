#!/usr/bin/env bash
# Puts the mod as it's built right now (mods/minimods/) on the shared server,
# and switches to it during the match.
#   ./src/server/update.sh HOST "WHAT'S NEW" ["MORE" ...]
#                                          HOST is an ssh name, for example u1.
#                                          Players see each of these as a line in the chat
#   ./src/server/update.sh HOST status     who's playing?
# Ends with DONE, or with FAILED and the reason; then the old version plays on.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/../.."
HOST="${1:-u1}"
if [ "${2:-}" = status ]; then exec ssh "$HOST" python3 -B /srv/quake/bin/quake_server.py status; fi

FILES=(minimods.pk3 the_very_end_of_you.pk3)
for f in "${FILES[@]}"; do
    [ -f "mods/minimods/$f" ] || { echo "FAILED: mods/minimods/$f is missing (run ./src/build.sh)"; exit 1; }
done
VERSION="$(date +%Y%m%d-%H%M%S)-$(cd mods/minimods && cat "${FILES[@]}" | sha256sum | cut -c1-6)"
DIR="/srv/quake/versions/$VERSION"
# what the players see in the chat (G_NewsLoad in g_live.c): the version, then a line for each change
if [ $# -gt 1 ] && [ "$2" != --first ]; then NEWS=("${@:2}"); else NEWS=("Small changes"); fi
news=$(printf '%s\n' "$VERSION" "${NEWS[@]}" | base64 -w0)
[ "$(printf %s "$news" | base64 -d | wc -c)" -lt 850 ] || { echo "FAILED: that's too much text for the chat (at most about 800 letters)"; exit 1; }
tar c -C mods/minimods "${FILES[@]}" | ssh "$HOST" "set -e; umask 022
    mkdir -p $DIR.part/minimods; tar x --no-same-owner -C $DIR.part/minimods; echo $news | base64 -d > $DIR.part/minimods/news.txt; chmod -R a+rX $DIR.part; mv $DIR.part $DIR"
sent=$(cd mods/minimods && sha256sum "${FILES[@]}")
there=$(ssh "$HOST" "cd $DIR/minimods && sha256sum ${FILES[*]}")
[ "$sent" = "$there" ] || { echo "FAILED: the files didn't arrive on $HOST in one piece"; exit 1; }

if [ "${2:-}" = --first ]; then
    ssh "$HOST" "ln -sfn $DIR /srv/quake/state/current; chown -h quake:quake /srv/quake/state/current"
    exit 0
fi
ssh "$HOST" python3 -B /srv/quake/bin/quake_server.py update "$VERSION"
