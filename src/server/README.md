# The shared server, and updates during a match

The server at home runs six matches next to each other, one for each mod:

| | Shattered Void | Slag Works | Zero Hour | Zero G | Grave Moon | Broadside |
|---|---|---|---|---|---|---|
| Port | 27960 | 27961 | 27962 | 27963 | 27964 | 27965 |
| Service | `quake-server` | `quake-slagworks` | `quake-zerohour` | `quake-zerog` | `quake-gravemoon` | `quake-broadside` |
| Settings in `/etc/quake-server/` | `config.json` | `slagworks.json` | `zerohour.json` | `zerog.json` | `gravemoon.json` | `broadside.json` |
| Writes in `/srv/quake/` | `state` | `state-slagworks` | `state-zerohour` | `state-zerog` | `state-gravemoon` | `state-broadside` |
| Players find it with | `live/server.txt` | `live/server-slagworks.txt` | `live/server-zerohour.txt` | `live/server-zerog.txt` | `live/server-gravemoon.txt` | `live/server-broadside.txt` |

The game itself only looks for servers on ports 27960 to 27963. Our Multiplayer menu also asks 27964
to 27967 of a computer it found (`ArenaServers_MorePorts` in `q3_ui/ui_servers2.c`).

They don't touch each other: an update of one leaves the other matches alone. A new version of the mod or the map can go
live in the middle of a match: the server and all players switch at the same
moment, and the match continues with the same scores, time, positions, health,
armor, guns, ammo, power-ups, items and platforms. Everybody's screen stands
still for roughly half a second. Things in flight, smoke, mines and gore are gone.

| Command | What it does |
|---|---|
| `./src/server/setup.sh HOST SUBNET` | install the server (again) |
| `./src/server/update.sh HOST "Spiders come out of walls" "More ammo"` | go live with what's in `mods/shatteredvoid/` now; each text is a line in the players' chat |
| `./src/server/update.sh HOST slagworks "New gun"` | the same for Slag Works (or `zerohour`, `zerog`, `gravemoon`, `broadside`) |
| `./src/server/update.sh HOST status` | who is playing, and can they get updates? |

Changing the server program itself needs `setup.sh`, and that ends the matches.

## What happens in an update

1. `update.sh` copies the two `.pk3` files to `/srv/quake/versions/` on the server.
2. The server starts the new version next to the match, on a copy of the match.
   If that doesn't work, it stops here and nobody notices.
3. The players see nothing of this. The helper next to each game
   (`live/helper.sh` or `live/helper.ps1`, started by `play.sh` /
   `play.bat`) downloads the files and says "ready".
4. If one player isn't ready within 5 seconds, nobody switches. `update.sh` says
   who and why.
5. As soon as everybody is ready, the game writes the match to `live.txt`, loads the map again with the
   new files and reads the match back in (`src/ioq3/code/game/g_live.c`). The
   players' games find the new files on their own disk.

Someone who was dead gets a normal spawn, and so does someone whose place is
inside a wall in the new map. In the half second that a player's game is loading,
they aren't in the match, so they can't be hit.

## What's new, in the chat

A moment after an update every player sees in the chat what changed: the texts given to
`update.sh`, one after the other (it says "Small changes" without them). Whoever joins later gets them once
too; `mm_news` in their own settings remembers which version they've read about. The texts are in
`news.txt` next to the version's `.pk3` files. Code: `G_NewsLoad()` in `game/g_live.c`, `CG_News()` in `cgame/cg_info.c`.

## Sleeping

After 5 minutes without players the game program stops. `quake_server.py` then answers
the players' server lists itself, so the server stays in the Multiplayer list, and
starts the game again when somebody joins. That takes about 3 seconds, and it's a
new match. An update while it sleeps is tested right away and used from the next start.
Other time: `"sleep_after": SECONDS` in `config.json` (0 = never sleep).

## On the server

`quake-server.service` runs `quake_server.py` as the user `quake`, which can only
write in `/srv/quake/state`. Log: `journalctl -u quake-server`. First map:
`/etc/quake-server/config.json`. Game settings: `server.cfg` (for one mod only:
`"set": {"fraglimit": 50}` in its config file). Old versions stay in
`/srv/quake/versions/` and can be deleted, except the one that's being played.
UDP is the game, TCP on the same port the downloads. There is no password:
everybody the firewall lets in can play, so only open it for a network you trust.
The players' games find the server through `live/server.txt`.
