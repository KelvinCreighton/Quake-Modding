# Minimods

A collection of small mods that run together. Each one has its own on/off
setting (a *cvar*) that you can change in the console (press `~`).

```
./play.sh minimods
```

| Mini mod        | Switch          | Default | What it does |
|-----------------|-----------------|---------|--------------|
| Antigravity gun | `mm_antigrav`   | 1 (on)  | Everyone spawns with weapon 11 (key `g`). Its green orb flips the target's gravity for 5 seconds: they fall *up*, stick to the ceiling, then drop back down. |

Type e.g. `mm_antigrav 0` in the console to turn one off. Switches are saved,
and most take effect the next time you respawn (or type `map_restart`).

## How it's built

The mini mods are changes to the game code in `src/ioq3/code/`, marked with
`minimods` comments. After changing the code, rebuild with:

```
./src/build.sh
```

This writes `vm/qagame.qvm` (server rules) and `vm/cgame.qvm` (what you see
and hear) into this folder. QVM files run on Linux and Windows, so building
on Linux is enough.

| File / folder            | What it is                                  |
|--------------------------|---------------------------------------------|
| `vm/*.qvm`               | compiled game code (built by `src/build.sh`) |
| `scripts/minimods.shader`| materials for the mini mods' effects         |
| `autoexec.cfg`           | key bindings and messages run when the mod loads |
| `description.txt`        | name shown in the Mods menu                  |

## Antigravity gun: where the code is

| File (in `src/ioq3/code/`) | Part |
|-----------------------------|------|
| `game/bg_public.h`          | `WP_ANTIGRAV`, `PW_ANTIGRAV`, and the tuning numbers (`ANTIGRAV_DURATION`, `ANTIGRAV_FIRE_TIME`, `ANTIGRAV_SPEED`) |
| `game/bg_pmove.c`, `game/bg_slidemove.c` | `PM_Gravity()` flips gravity while the effect is on |
| `game/g_missile.c`          | `fire_antigrav()` and what happens on a hit |
| `game/g_client.c`           | giving the gun on spawn when `mm_antigrav` is 1 |
| `cgame/cg_*.c`              | orb look, green glow on the victim, on-screen countdown |
