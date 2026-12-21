# Minimods

A collection of small mods that run together. Each one has its own on/off
setting (a *cvar*) that you can change in the console (press `~`).

```
./play.sh minimods
```

| Mini mod        | Switch          | Default | What it does |
|-----------------|-----------------|---------|--------------|
| Antigravity gun | `mm_antigrav`   | 1 (on)  | A green railgun (weapon 11, key `g`) that fires exactly like the railgun, but instead of doing damage it flips the target's gravity for 5 seconds: they fall *up*, stick to the ceiling, then drop back down. Unlimited ammo. On maps where it's placed as a pickup (see `maps/`), that's the only way to get it. On other maps everyone spawns with it. |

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
| `maps/<map>.add`         | extra items/entities added to a map when it loads (see below) |
| `description.txt`        | name shown in the Mods menu                  |

## Adding items to maps (`maps/<map>.add`)

`maps/q3tourney6.add` puts an antigravity gun on pillar A2 in each base of
q3tourney6. A `.add` file lists extra entities in the same format a map file
uses, so it works for any item or entity:

```
{
"classname" "weapon_antigrav"
"origin" "214 -688 160"
}
```

- `origin` is x y z. Put the item a little above the surface and it drops
  onto it when the map loads.
- To find a spot, stand there in-game and type `viewpos` in the console.
- Any item name works, e.g. `weapon_rocketlauncher`, `item_quad`, `item_armor_body`.
- The original map file is not changed.

## Antigravity gun: where the code is

| File (in `src/ioq3/code/`) | Part |
|-----------------------------|------|
| `game/bg_public.h`          | `WP_ANTIGRAV`, `PW_ANTIGRAV`, and the tuning numbers (`ANTIGRAV_DURATION`, `ANTIGRAV_FIRE_TIME`) |
| `game/bg_pmove.c`, `game/bg_slidemove.c` | `PM_Gravity()` flips gravity while the effect is on |
| `game/g_weapon.c`           | `Rail_Fire()` (shared with the railgun) and `G_AntigravHit()` |
| `game/g_client.c`, `game/g_items.c` | spawning with it, or pickup-only when the map has it placed |
| `game/g_spawn.c`            | `G_SpawnExtraEntities()` loads `maps/<map>.add` |
| `cgame/cg_*.c`              | green rail look (`CG_RailColor`), green glow on the victim, on-screen countdown |
