# Quake-Modding

A ready-to-run **Quake III Arena** modding environment built on
[ioquake3](https://ioquake3.org) (the maintained open-source Quake 3 engine).
Clone it and play on Linux or Windows (64-bit).

## Quick start

```
git clone https://github.com/KelvinCreighton/Quake-Modding.git
cd Quake-Modding
```

**One-time step:** put your `pak0.pk3` into `game/baseq3/` (see below).

| Platform | Run              |
|----------|------------------|
| Linux    | `./play.sh`      |
| Windows  | double-click `play.bat` |

This starts the Shattered Void mod. For normal Quake 3 without mods, use
`./play.sh baseq3` or `play.bat baseq3`. To play another mod, add its folder name
from `mods/`: `./play.sh example` or `play.bat example`. See [mods/README.md](mods/README.md) for how to make one.

You can also start the game normally and load a mod from the **Mods** menu.

Extra arguments go straight to the game, e.g. `./play.sh +map q3dm17` or
`play.bat +set r_mode -1 +set r_customwidth 2560 +set r_customheight 1440`.

Linux needs SDL2 (most desktops already have it): `sudo apt install libsdl2-2.0-0`.

## Why pak0.pk3 isn't in the repo

id Software released the Quake 3 **engine source code** as open source (GPL) in 2005,
but the **game data** in `baseq3/pak0.pk3` (maps, models, textures, sounds) is still
copyrighted and sold on Steam and GOG. So it can't go in a public repo. Also, at 479 MB
it's larger than GitHub allows for a single file.

Get it from your own copy of Quake III Arena:

- **Steam / GOG on the same machine:** just run the launcher. It looks for the usual
  install folders and copies `pak0.pk3` in by itself.
- **Anywhere else:** copy `baseq3/pak0.pk3` from that install into `game/baseq3/`.

`.gitignore` makes sure it never gets committed by accident.
The expected file is 479,493,658 bytes, MD5 `1197ca3df1e65f3c380f8abc10ca43bf`.

## Layout

```
play.sh / play.bat     launchers (Linux / Windows)
game/                  the game install, shared by both platforms
  ioquake3.x86_64      Linux engine        ioquake3.x86_64.exe  Windows engine
  ioq3ded.x86_64       Linux server        ioq3ded.x86_64.exe   Windows server
  renderer_*.so/.dll   renderers           SDL264.dll           Windows SDL
  baseq3/
    pak0.pk3           retail game data (you add this, not in git)
    pak1-8.pk3         official 1.32 point-release patch data
    vm/*.qvm           game code (cgame, qagame, ui), platform independent
    *.so / *.dll       same game code as native libraries
mods/                  YOUR MODS: one folder per mod (see mods/README.md)
  example/             starter mod (low gravity)
  shatteredvoid/       Shattered Void: its map and all the new guns, spiders, ...
    shatteredvoid.pk3  built by src/build.sh, don't edit
  slagworks/           Slag Works: a mod of its own for the map with that name
    slagworks.pk3      built by src/build.sh, don't edit
  zerohour/            Zero Hour: a mod of its own, a clock tower above a neon city
    zerohour.pk3       built by src/build.sh, don't edit
  zerog/               Zero G: a mod of its own, a space station where walls are floors
    zerog.pk3          built by src/build.sh, don't edit
  gravemoon/           Grave Moon: zombies, still a test (its README says how to try it)
  broadside/           Broadside: a mod of its own, two pirate ships that sink each other
    broadside.pk3      built by src/build.sh, don't edit
src/
  ioq3/                ioquake3 game source (game rules, client effects, menus)
  shatteredvoid/       Shattered Void: files you edit (shaders, map .add files)
  slagworks/           Slag Works: its code, map, pictures and sounds
  zerohour/            Zero Hour: the same
  zerog/               Zero G: the same
  gravemoon/           Grave Moon: the same
  broadside/           Broadside: the same
  build.sh             compiles the code and packs the mods (Linux)
home/                  your configs, screenshots, demos, logs (made on first run, not in git)
```

## Playing on our server

1. Start the game: `./play.sh`, or double-click `play.bat` on Windows.
2. **Multiplayer** → pick **Shattered Void**, **Slag Works**, **Zero Hour**, **Zero G**, **Grave Moon** or **Broadside** in the list → **Fight**.
   Each has a match of its own, and the game changes to the right mod by itself.

There is no password. The addresses are in `live/server*.txt`.
`./play.sh join` / `play.bat join` skips the menu and goes straight into Shattered Void,
`./play.sh join slagworks` into Slag Works, `./play.sh join zerohour` into Zero Hour, `./play.sh join zerog` into Zero G, `./play.sh join gravemoon` into Grave Moon, `./play.sh join broadside` into Broadside.

New versions of the mod and the map arrive by themselves, even in the
middle of a match: a small helper downloads them while you play, and then everybody
switches at once and the match continues. How that works, and how to run such a
server: [src/server/README.md](src/server/README.md).

## Playing together on a LAN

Everyone needs this repo and their own `pak0.pk3`. Only the host has to be up to date:
the others get the host's version of the mod and its maps automatically when they join
(a few seconds). Their controls and settings stay as they are.

**Host**
1. Start the game (`./play.sh` or `play.bat`).
2. **Mods** → **Shattered Void** → **Load**.
3. **Multiplayer** → **Create** → pick a map (e.g. *Shattered Void*,
   *Slag Works*, *Zero Hour*), add bots if you like, then **Fight**.
   In a match on our server everybody can add and remove bots too (Esc > Add Bots, Remove Bots).
4. Tell the others your IP address (`hostname -I` on Linux, `ipconfig` on Windows).

**Everyone else**
- **Multiplayer** → set *Servers* to **Local** → pick the game, or
- `./play.sh +connect 192.168.1.x` (Windows: `play.bat +connect 192.168.1.x`).

The game switches to the host's mod by itself, and downloads the mod's `.pk3` files that
are different or missing. That happens when you join, so after an update the host
restarts the game and everyone joins again. Changes to the game program, `play.sh` /
`play.bat` or `autoexec.cfg` don't come along: those still need a `git pull`.

Always start the game with `play.sh` / `play.bat`: they turn the downloads on, and they
keep `home/<mod>/` tidy. Downloads land there and are used instead of the files in
`mods/`, until a `git pull` brings something newer (older ones are moved to
`home/<mod>/old-downloads/`). Downloads are on for any server you join, so only join
people you trust. To turn them off: `./play.sh +set cl_allowDownload 0`.

The host's firewall must allow UDP port 27960 (Linux: `sudo ufw allow 27960/udp`;
Windows asks the first time). A game hosted this way isn't visible on the
internet unless you forward that port on your router.

## Launcher details

The launchers set `fs_homepath` to `home/`, so everything the game writes stays in
this folder instead of `~/.q3a` or `%APPDATA%\Quake3`. They also point the engine's
extra search path (`fs_steampath`) at `mods/`, so it reads mods straight from there.

## Changing game code

The game code lives in `src/ioq3/code/` (`game/` = server rules,
`cgame/` = what players see and hear). After editing, run `./src/build.sh`.
It needs `gcc`, `make` and `python3` (`sudo apt install build-essential python3`),
and builds `mods/shatteredvoid/shatteredvoid.pk3`, which runs on Linux and Windows.

## Versions

- Engine: ioquake3 `1.36_GIT_8d2c2b4` (2025-05-15), from files.ioquake3.org
- Patch paks: `quake3-latest-pk3s.zip` from files.ioquake3.org (identical to id's 1.32 patch)
