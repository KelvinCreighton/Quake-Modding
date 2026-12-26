#!/usr/bin/env bash
# Installs the shared Quake servers on another computer, over ssh (as root):
# one for each mod, next to each other.
#   ./src/server/setup.sh HOST SUBNET [MOD]   e.g. setup.sh u1 192.168.1.0/24
# Running it again updates the server program and restarts the servers (that ends
# the matches; with MOD, only that one's); the versions stay. SUBNET is who may connect.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/../.."
HOST="${1:?which computer?}"; SUBNET="${2:?which network may connect, like 192.168.1.0/24?}"
MODS="${3:-shatteredvoid slagworks}"
[ -f game/baseq3/pak0.pk3 ] || { echo "ERROR: game/baseq3/pak0.pk3 is missing"; exit 1; }

ssh "$HOST" bash -s <<'REMOTE'
set -euo pipefail
id quake >/dev/null 2>&1 || useradd --system --home-dir /srv/quake --shell /usr/sbin/nologin quake
mkdir -p /srv/quake/{bin,game/baseq3,versions,state,state-slagworks} /etc/quake-server
chown quake:quake /srv/quake/state /srv/quake/state-slagworks; chmod 700 /srv/quake/state /srv/quake/state-slagworks
if [ ! -f /etc/quake-server/config.json ]; then
    printf '{"port": 27960, "map": "shattered_void", "name": "Shattered Void"}\n' > /etc/quake-server/config.json
fi
if [ ! -f /etc/quake-server/slagworks.json ]; then
    printf '{"port": 27961, "map": "slag_works", "name": "Slag Works", "mod": "slagworks", "state": "/srv/quake/state-slagworks", "socket": "/run/quake-slagworks/control.sock"}\n' > /etc/quake-server/slagworks.json
fi
chown -R root:quake /etc/quake-server; chmod 750 /etc/quake-server; chmod 640 /etc/quake-server/*.json
REMOTE

# (replaced, not written over: a running server may be using the file)
tar c -C game ioq3ded.x86_64 baseq3 | ssh "$HOST" tar x --no-same-owner --unlink-first -C /srv/quake/game
tar c -C src/server quake_server.py server.cfg | ssh "$HOST" tar x --no-same-owner -C /srv/quake/bin
for mod in $MODS; do
    case "$mod" in
        shatteredvoid) service=quake-server; config=config.json; state=/srv/quake/state ;;
        slagworks) service=quake-slagworks; config=slagworks.json; state=/srv/quake/state-slagworks ;;
        *) echo "ERROR: there is no server for '$mod'"; exit 1 ;;
    esac
    sed "s|@SUBNET@|$SUBNET|; s|@MOD@|$mod|; s|@CONFIG@|/etc/quake-server/$config|; s|@STATE@|$state|; s|@SERVICE@|$service|" \
        src/server/quake-server.service | ssh "$HOST" "cat > /etc/systemd/system/$service.service"
    if ! ssh "$HOST" test -d $state/current/$mod; then
        ./src/server/update.sh "$HOST" "$mod" --first
    fi
    ssh "$HOST" "systemctl daemon-reload && systemctl enable -q $service && systemctl restart $service"
done
echo "Installed. There is no password, so the firewall decides who can play."
echo "Its firewall has to let $SUBNET in on ports 27960 and 27961, UDP (game) and TCP (downloads)."
