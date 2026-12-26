#!/usr/bin/env bash
# Gets new versions of the mod from the server you joined, while you play.
# play.sh starts it; you never have to.
#   helper.sh once ADDRESS [MOD]  get what the server plays right now, then stop
#                           (1 = can't reach it, 2 = didn't get every file)
#   helper.sh PID ADDRESS [MOD]   keep doing that, and the next version, until PID ends
# It only ever adds .pk3 files to home/MOD/ (shatteredvoid), and only if they're complete.
set -u
cd "$(dirname "$(readlink -f "$0")")/.."
MOD="${3:-shatteredvoid}"
DIR="home/$MOD"
ADDRESS="${2:?which server?}"
URL="http://$ADDRESS"
[[ "$ADDRESS" == *:* ]] || URL="$URL:27960"
mkdir -p "$DIR"
declare -A HAVE=()      # checksums of files the game can find

ask() { curl -sS --fail --connect-timeout 2 --max-time 5 "$@"; }

look_around() {         # what do we have already?
    local sum file
    while read -r sum file; do
        if [ -n "$sum" ]; then HAVE[$sum]="$file"; fi
    done < <(sha256sum "$DIR"/*.pk3 "mods/$MOD"/*.pk3 2>/dev/null)
}

get() {                 # get SHA SIZE NAME PATH VERSION
    local sha="$1" size="$2" name="$3" path="$4" version="$5" part error sum
    [[ "$name" =~ ^[A-Za-z0-9_-]+\.pk3$ && "$sha" =~ ^[0-9a-f]{64}$ ]] || return 1
    if [ -n "${HAVE[$sha]:-}" ] && [ -f "${HAVE[$sha]}" ]; then return 0; fi
    part="$DIR/${name%.pk3}.part"
    # (speed limit, so the download can't make your game stutter)
    if ! error=$(curl -sS --fail --connect-timeout 2 --max-time 60 --limit-rate 3M \
            -o "$part" "$URL$path" 2>&1); then
        trouble "$version" "$name: $error"
        return 1
    fi
    sum=$(sha256sum "$part" | cut -c1-64)
    if [ "$sum" != "$sha" ]; then
        trouble "$version" "$name arrived damaged ($(stat -c %s "$part") of $size bytes)"
        return 1
    fi
    if ! error=$(mv -f "$part" "$DIR/${name%.pk3}.${sha:0:8}.pk3" 2>&1); then
        trouble "$version" "$error"
        return 1
    fi
    HAVE[$sha]="$DIR/${name%.pk3}.${sha:0:8}.pk3"
    echo "$(date +%T) got $name ($size bytes)"
}

trouble() {
    echo "$(date +%T) problem: $2"
    ask -G "$URL/trouble" --data-urlencode "version=$1" --data-urlencode "why=$2" >/dev/null 2>&1
}

check() {               # one round
    local list which sha size name path now next ok=1 key
    list=$(ask "$URL/list" 2>&1) || { LAST="$list"; return 1; }
    read -r which now next <<< "$list"
    [ "$which" = version ] || { LAST="strange answer from $URL"; return 1; }
    REACHED=2
    key="$now $next"
    if [ "$key" = "${DONE:-}" ]; then return 0; fi
    while read -r which sha size name path; do
        case "$which" in
            now) get "$sha" "$size" "$name" "$path" "$now" || ok=0 ;;
            next) if [ "$1" != once ]; then get "$sha" "$size" "$name" "$path" "$next" || ok=0; fi ;;
        esac
    done <<< "$list"
    [ "$ok" = 1 ] || { LAST="couldn't get every file"; return 1; }
    if [ "$next" != - ] && [ "$1" != once ]; then
        ask -G "$URL/ready" --data-urlencode "version=$next" >/dev/null || return 1
        echo "$(date +%T) ready for $next"
    fi
    DONE="$key"
}

look_around
if [ "${1:-once}" = once ]; then
    REACHED=1
    check once || { echo "Couldn't get the latest version from $ADDRESS: $LAST"; exit "$REACHED"; }
    exit 0
fi
while kill -0 "$1" 2>/dev/null; do
    check loop || echo "$(date +%T) $LAST"
    sleep 1
done
