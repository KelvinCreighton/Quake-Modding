#!/usr/bin/env bash
# Installs the shared Quake servers on another computer, over ssh (as root):
# one for each mod, next to each other.
#   ./src/server/setup.sh HOST SUBNET [MOD]   e.g. setup.sh u1 192.168.1.0/24
# Running it again updates the server program and restarts the servers (that ends
# the matches; with MOD, only that one's); the versions stay. SUBNET is who may connect.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/../.."
HOST="${1:?which computer?}"; SUBNET="${2:?which network may connect, like 192.168.1.0/24?}"
MODS="${3:-shatteredvoid slagworks zerohour zerog gravemoon broadside}"
[ -f game/baseq3/pak0.pk3 ] || { echo "ERROR: game/baseq3/pak0.pk3 is missing"; exit 1; }

ssh "$HOST" bash -s <<'REMOTE'
set -euo pipefail
id quake >/dev/null 2>&1 || useradd --system --home-dir /srv/quake --shell /usr/sbin/nologin quake
mkdir -p /srv/quake/{bin,game/baseq3,versions,state,state-slagworks,state-zerohour,state-zerog,state-gravemoon,state-broadside} /etc/quake-server
chown quake:quake /srv/quake/state{,-slagworks,-zerohour,-zerog,-gravemoon,-broadside}; chmod 700 /srv/quake/state{,-slagworks,-zerohour,-zerog,-gravemoon,-broadside}
if [ ! -f /etc/quake-server/config.json ]; then
    printf '{"port": 27960, "map": "shattered_void", "name": "Shattered Void"}\n' > /etc/quake-server/config.json
fi
if [ ! -f /etc/quake-server/slagworks.json ]; then
    printf '{"port": 27961, "map": "slag_works", "name": "Slag Works", "mod": "slagworks", "state": "/srv/quake/state-slagworks", "socket": "/run/quake-slagworks/control.sock"}\n' > /etc/quake-server/slagworks.json
fi
if [ ! -f /etc/quake-server/zerohour.json ]; then
    printf '{"port": 27962, "map": "zero_hour", "name": "Zero Hour", "mod": "zerohour", "state": "/srv/quake/state-zerohour", "socket": "/run/quake-zerohour/control.sock"}\n' > /etc/quake-server/zerohour.json
fi
if [ ! -f /etc/quake-server/zerog.json ]; then
    printf '{"port": 27963, "map": "zero_g", "name": "Zero G", "mod": "zerog", "state": "/srv/quake/state-zerog", "socket": "/run/quake-zerog/control.sock"}\n' > /etc/quake-server/zerog.json
fi
if [ ! -f /etc/quake-server/gravemoon.json ]; then
    printf '{"port": 27964, "map": "grave_moon", "name": "Grave Moon", "mod": "gravemoon", "state": "/srv/quake/state-gravemoon", "socket": "/run/quake-gravemoon/control.sock"}\n' > /etc/quake-server/gravemoon.json
fi
if [ ! -f /etc/quake-server/broadside.json ]; then
    printf '{"port": 27965, "map": "broadside", "name": "Broadside", "mod": "broadside", "state": "/srv/quake/state-broadside", "socket": "/run/quake-broadside/control.sock", "set": {"fraglimit": 50}}\n' > /etc/quake-server/broadside.json
fi
chown -R root:quake /etc/quake-server; chmod 750 /etc/quake-server; chmod 640 /etc/quake-server/*.json
REMOTE

tar c -C game ioq3ded.x86_64 baseq3 | ssh "$HOST" tar x --no-same-owner -C /srv/quake/game
tar c -C src/server quake_server.py server.cfg | ssh "$HOST" tar x --no-same-owner -C /srv/quake/bin
for mod in $MODS; do
    case "$mod" in
        shatteredvoid) service=quake-server; config=config.json; state=/srv/quake/state ;;
        slagworks|zerohour|zerog|gravemoon|broadside) service=quake-$mod; config=$mod.json; state=/srv/quake/state-$mod ;;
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
echo "Its firewall has to let $SUBNET in on ports 27960 to 27965, UDP (game) and TCP (downloads)."
