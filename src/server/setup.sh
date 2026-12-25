#!/usr/bin/env bash
# Installs the shared Quake server on another computer, over ssh (as root).
#   ./src/server/setup.sh HOST SUBNET      e.g. setup.sh u1 192.168.1.0/24
# Running it again updates the server program and restarts it (that ends the
# match); the password and the versions stay. SUBNET is who may connect.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/../.."
HOST="${1:?which computer?}"; SUBNET="${2:?which network may connect, like 192.168.1.0/24?}"
[ -f game/baseq3/pak0.pk3 ] || { echo "ERROR: game/baseq3/pak0.pk3 is missing"; exit 1; }

ssh "$HOST" bash -s <<'REMOTE'
set -euo pipefail
id quake >/dev/null 2>&1 || useradd --system --home-dir /srv/quake --shell /usr/sbin/nologin quake
mkdir -p /srv/quake/{bin,game/baseq3,versions,state} /etc/quake-server
chown quake:quake /srv/quake/state; chmod 700 /srv/quake/state
if [ ! -f /etc/quake-server/config.json ]; then
    # (easy to type: no letters or digits that look alike)
    PW=$(python3 -c "import secrets; print(''.join(secrets.choice('abcdefghjkmnpqrstuvwxyz23456789') for _ in range(10)))")
    printf '{"password": "%s", "port": 27960, "map": "mm_t6copy"}\n' "$PW" > /etc/quake-server/config.json
fi
chown -R root:quake /etc/quake-server; chmod 750 /etc/quake-server; chmod 640 /etc/quake-server/config.json
REMOTE

tar c -C game ioq3ded.x86_64 baseq3 | ssh "$HOST" tar x --no-same-owner -C /srv/quake/game
tar c -C src/server quake_server.py server.cfg | ssh "$HOST" tar x --no-same-owner -C /srv/quake/bin
sed "s|@SUBNET@|$SUBNET|" src/server/quake-server.service | ssh "$HOST" "cat > /etc/systemd/system/quake-server.service"
if ! ssh "$HOST" test -L /srv/quake/state/current; then
    ./src/server/update.sh "$HOST" --first
fi
ssh "$HOST" "systemctl daemon-reload && systemctl enable -q quake-server && systemctl restart quake-server"
echo "Installed. The password for the players is in /etc/quake-server/config.json on $HOST."
echo "Its firewall has to let $SUBNET in on port 27960, UDP (game) and TCP (downloads)."
