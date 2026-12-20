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

To play one of your mods, add its folder name from `mods/`: `./play.sh example`
or `play.bat example`. See [mods/README.md](mods/README.md) for how to make one.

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
  minimods/            collection of code mini mods with on/off switches
src/
  ioq3/                ioquake3 game source (game rules, client effects, menus)
  build.sh             compiles it into mods/minimods/vm/*.qvm (Linux)
home/                  your configs, screenshots, demos, logs (made on first run, not in git)
```

The launchers set `fs_homepath` to `home/`, so everything the game writes stays in
this folder instead of `~/.q3a` or `%APPDATA%\Quake3`. They also point the engine's
extra search path (`fs_steampath`) at `mods/`, so it reads mods straight from there.

## Changing game code

The game code lives in `src/ioq3/code/` (`game/` = server rules,
`cgame/` = what players see and hear). After editing, run `./src/build.sh`.
It needs `gcc` and `make` (`sudo apt install build-essential`), and builds
`.qvm` files that run on Linux and Windows.

## Versions

- Engine: ioquake3 `1.36_GIT_8d2c2b4` (2025-05-15), from files.ioquake3.org
- Patch paks: `quake3-latest-pk3s.zip` from files.ioquake3.org (identical to id's 1.32 patch)
