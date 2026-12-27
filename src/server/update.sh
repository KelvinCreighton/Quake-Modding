#!/usr/bin/env bash
# Puts a mod as it's built right now (in mods/) on the shared server,
# and switches to it during the match.
#   ./src/server/update.sh HOST [slagworks|zerohour|zerog|gravemoon|broadside] "WHAT'S NEW" ["MORE" ...]
#                                          HOST is an ssh name, for example u1.
#                                          Without a mod it's shatteredvoid.
#                                          Players see each of these as a line in the chat
#   ./src/server/update.sh HOST status     who's playing, in all of them?
# Ends with DONE, or with FAILED and the reason; then the old version plays on.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/../.."
HOST="${1:-u1}"
[ $# = 0 ] || shift
MOD=shatteredvoid
case "${1:-}" in shatteredvoid|slagworks|zerohour|zerog|gravemoon|broadside) MOD="$1"; shift ;; esac
run() {                 # run MOD COMMAND...
    local config=config.json
    [ "$1" = shatteredvoid ] || config="$1.json"
    shift
    ssh "$HOST" QUAKE_CONFIG=/etc/quake-server/$config python3 -B /srv/quake/bin/quake_server.py "$@"
}
if [ "${1:-}" = status ]; then
    for m in shatteredvoid slagworks zerohour zerog gravemoon broadside; do echo "== $m"; run $m status || true; done
    exit 0
fi

FILES=("$MOD.pk3" shattered_void.pk3)
# (the others have it too: for the cut-up player models)
STAGE="$(mktemp -d)"; trap 'rm -rf "$STAGE"' EXIT
for f in "${FILES[@]}"; do
    from="mods/$MOD/$f"; [ -f "$from" ] || from="mods/shatteredvoid/$f"
    [ -f "$from" ] || { echo "FAILED: $from is missing (run ./src/build.sh)"; exit 1; }
    cp "$from" "$STAGE/"
done
VERSION="$(date +%Y%m%d-%H%M%S)-$(cd "$STAGE" && cat "${FILES[@]}" | sha256sum | cut -c1-6)"
DIR="/srv/quake/versions/$VERSION"
# what the players see in the chat (G_NewsLoad in g_live.c): the version, then a line for each change
if [ $# -gt 0 ] && [ "$1" != --first ]; then NEWS=("$@"); else NEWS=("Small changes"); fi
news=$(printf '%s\n' "$VERSION" "${NEWS[@]}" | base64 -w0)
[ "$(printf %s "$news" | base64 -d | wc -c)" -lt 850 ] || { echo "FAILED: that's too much text for the chat (at most about 800 letters)"; exit 1; }
tar c -C "$STAGE" "${FILES[@]}" | ssh "$HOST" "set -e; umask 022
    mkdir -p $DIR.part/$MOD; tar x --no-same-owner -C $DIR.part/$MOD; echo $news | base64 -d > $DIR.part/$MOD/news.txt; chmod -R a+rX $DIR.part; mv $DIR.part $DIR"
sent=$(cd "$STAGE" && sha256sum "${FILES[@]}")
there=$(ssh "$HOST" "cd $DIR/$MOD && sha256sum ${FILES[*]}")
[ "$sent" = "$there" ] || { echo "FAILED: the files didn't arrive on $HOST in one piece"; exit 1; }

if [ "${1:-}" = --first ]; then
    state=/srv/quake/state
    [ $MOD = shatteredvoid ] || state=$state-$MOD
    ssh "$HOST" "ln -sfn $DIR $state/current; chown -h quake:quake $state/current"
    exit 0
fi
run $MOD update "$VERSION"
