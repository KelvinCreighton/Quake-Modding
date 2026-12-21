# Minimods

A collection of small mods that run together. Each one has its own on/off
setting (a *cvar*) that you can change in the console (press `~`).

```
./play.sh minimods
```

or start the game normally and pick **Minimods** in the **Mods** menu.

| Mini mod        | Switch          | Default | What it does |
|-----------------|-----------------|---------|--------------|
| Antigravity gun | `mm_antigrav`   | 1 (on)  | A green railgun (weapon 11, key `g`) that fires exactly like the railgun, but instead of doing damage it flips the target's gravity for 5 seconds: they fall *up*, stick to the ceiling, then drop back down. Unlimited ammo. On maps where it's placed as a pickup (see `src/minimods/maps/`), that's the only way to get it. On other maps everyone spawns with it. |
| MIRV launcher   | `mm_mirv`       | 1 (on)  | A glowing orange rocket launcher (weapon 12, key `h`). Its rocket explodes with a smaller blast and throws out 6 bomblets that bounce and go off about a second later. 5 shots per pickup. Same pickup/spawn rules as the antigravity gun. |

Type e.g. `mm_antigrav 0` in the console to turn one off. Switches are saved,
and most take effect the next time you respawn (or type `map_restart`).

## How it's built

The files you edit live in `src/`, and this folder only holds the result:

| Where | What |
|-------|------|
| `src/ioq3/code/` | game code; mini mod changes are marked with `minimods` comments |
| `src/minimods/scripts/minimods.shader` | materials for the mini mods' effects |
| `src/minimods/maps/<map>.add` | extra items added to maps (see below) |
| `mods/minimods/minimods.pk3` | **built** by `./src/build.sh`: the compiled code plus everything in `src/minimods/` |
| `mods/minimods/autoexec.cfg` | key bindings run when the mod loads (must stay outside the .pk3) |
| `mods/minimods/description.txt` | name shown in the Mods menu |

After changing anything in `src/`, run:

```
./src/build.sh
```

then restart the map. The .pk3 runs on Linux and Windows, so building on
Linux is enough. Commit the new `minimods.pk3` so others get the change.

## Adding items to maps (`maps/<map>.add`)

`src/minimods/maps/q3tourney6.add` puts an antigravity gun on pillar A2 and a
MIRV launcher on pillar A3 in each base of q3tourney6. A `.add` file lists extra entities in the same format a map file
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
- Run `./src/build.sh` afterwards to pack it into the mod.

## Antigravity gun: where the code is

| File (in `src/ioq3/code/`) | Part |
|-----------------------------|------|
| `game/bg_public.h`          | `WP_ANTIGRAV`, `PW_ANTIGRAV`, and the tuning numbers (`ANTIGRAV_DURATION`, `ANTIGRAV_FIRE_TIME`) |
| `game/bg_pmove.c`, `game/bg_slidemove.c` | `PM_Gravity()` flips gravity while the effect is on |
| `game/g_weapon.c`           | `Rail_Fire()` (shared with the railgun) and `G_AntigravHit()` |
| `game/g_client.c`, `game/g_items.c` | spawning with it, or pickup-only when the map has it placed |
| `game/g_spawn.c`            | `G_SpawnExtraEntities()` loads `maps/<map>.add` |
| `cgame/cg_*.c`              | green rail look (`CG_RailColor`), green glow on the victim, on-screen countdown |

## MIRV launcher: where the code is

| File (in `src/ioq3/code/`) | Part |
|-----------------------------|------|
| `game/bg_public.h`          | `WP_MIRV` and the tuning numbers (`MIRV_*`: damage, number of bomblets, fuse time...) |
| `game/g_missile.c`          | `fire_mirv()` (a modified rocket) and `G_MirvSplit()` (throws the bomblets) |
| `game/g_weapon.c`           | `Weapon_Mirv_Fire()` |
| `cgame/cg_weapons.c`, `cgame/cg_ents.c` | rocket look and orange glow (`minimods/mirvGlow` shader) |
