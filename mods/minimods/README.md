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
| MIRV launcher   | `mm_mirv`       | 1 (on)  | A glowing orange rocket launcher (weapon 12, key `h`). Its rocket flies in a shallow arc and splits into 6 small rockets after 3 seconds, when it hits something, or earlier when you click again ("CLICK TO SPLIT" shows while it's in the air). The small rockets pop up and rain down in steep arcs. You can't fire a second MIRV while one is in the air. 5 shots per pickup. Same pickup/spawn rules as the antigravity gun. |
| Drop all        | `mm_dropall`    | 1 (on)  | When you die you drop every weapon you carry (not just the one in your hand), spread in a circle. Each keeps exactly the ammo you had, so an empty gun is still empty when picked up. Gauntlet, machine gun and grappling hook don't drop (everyone spawns with those). Off = normal Quake 3 (only the weapon in your hand, with default ammo). |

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
| `game/bg_public.h`          | `WP_MIRV`, `STAT_MIRV_ACTIVE` and the tuning numbers (`MIRV_*`: arc, split time, number of small rockets, damage...) |
| `game/bg_misc.c`            | per-projectile gravity: a `TR_GRAVITY` trajectory uses `trDuration` as its gravity when set |
| `game/bg_pmove.c`           | blocks firing while your MIRV is in the air (so the click splits it instead) |
| `game/g_missile.c`          | `fire_mirv()`, `G_MirvSplit()` (split in the air) and `G_MirvRelease()` (launches the small rockets) |
| `game/g_active.c`           | the click-to-split check |
| `cgame/cg_ents.c`           | rockets point along their arc, small rockets drawn smaller, orange glow on the main rocket |
| `cgame/cg_draw.c`           | the "CLICK TO SPLIT" hint |

## Drop all: where the code is

`TossClientItems()` in `src/ioq3/code/game/g_combat.c`. A dropped gun's ammo is
stored in the item's `count` (`-1` = no ammo), which `Pickup_Weapon()` in
`g_items.c` gives to whoever picks it up.
