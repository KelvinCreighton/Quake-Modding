# Minimods

A collection of small mods that run together. Each one has its own on/off
setting (a *cvar*) that you can change in the console (press `~`).

```
./play.sh minimods
```

or start the game normally and pick **Minimods** in the **Mods** menu.

| Mini mod        | Switch          | Default | What it does |
|-----------------|-----------------|---------|--------------|
| Mine launcher   | `mm_mines`      | 1 (on)  | A grenade launcher (weapon 11, key `g`) whose grenades become land mines. A mine sticks wherever it first hits: floor, wall or ceiling, no bouncing (it does bounce off players). 1 second later it arms (a blinking red light) and then explodes like a grenade when anyone, you included, comes within 96 units in sight of it. Shooting a mine with anything, or an explosion near it, sets it off too, so mines chain. You can have 10 out: firing an 11th removes your oldest. Mines disappear after 2 minutes. 10 shots per pickup. On maps where it's placed as a pickup (see `src/minimods/maps/`), that's the only way to get it. On other maps everyone spawns with it. |
| MIRV launcher   | `mm_mirv`       | 1 (on)  | A glowing orange rocket launcher (weapon 12, key `h`). Its rocket flies in a shallow arc and splits into 36 small rockets that pop up and rain down in steep arcs. You can have as many in the air as you like: each press of the **zoom key** splits your oldest one ("ZOOM TO SPLIT (3)" shows how many are waiting; zoom only zooms when none are in the air). They also split by themselves after 1.5 seconds or when they hit something. 5 shots per pickup. Same pickup/spawn rules as the mine launcher. |
| Swap gun        | `mm_swap`       | 1 (on)  | A purple railgun (weapon 13, key `j`): railgun beam, but it fires as fast as the BFG (5 shots a second while you hold fire). Instead of doing damage you completely swap with the first player you hit: position, view direction, speed and crouch. Holds 50 shots, and picking up another never gives more than 50. It is a bit forgiving: a beam that passes within 10 units of a player still hits. Same pickup/spawn rules as the mine launcher. |
| Freeze gun      | `mm_freeze`     | 1 (on)  | An icy shotgun (weapon 14, key `k`): shotgun spread and fire rate, no damage. Every player a pellet hits is frozen in ice for 1 second: they keep sliding or flying with the speed they had (no friction, gravity still pulls) and can't move, jump, turn, shoot, switch weapons or use items. While frozen nothing can hurt or push them: no damage, no knockback, no black-hole pull, no swapping, no refreezing, and they don't set off mines. Only the map itself still counts (falling into the void, lava, crushers). 10 shots per pickup. Same pickup/spawn rules as the mine launcher. |
| Smoke launcher  | `mm_smoke`      | 1 (on)  | The grenade launcher (weapon 15, key `l`; same grenades, damage and fire rate), but every explosion also leaves a thick cloud of grey smoke that lasts 5 seconds and reaches about 200 units. It hides players, their crosshair names too, and hazes your view while you stand in it. Bots can't see through it either. 10 shots per pickup. Same pickup/spawn rules as the mine launcher. |
| Stacking teleporters | (always on) | | You can pick up more personal teleporters while holding one; each use spends one ("x3" next to the icon shows how many). |
| Guided rockets  | `mm_guided`     | 1 (on)  | Your rocket launcher rockets steer to where you point the mouse, all of them at once. They turn gradually (at most 150 degrees per second), so they lag behind the mouse, then follow the line you are pointing along. They fly straight on while you are dead or frozen. MIRV rockets are not guided. Tuning: `GUIDED_*` in `game/bg_public.h`, code: `G_GuideRocket()` in `game/g_missile.c`. |
| Black hole BFG  | `mm_blackhole`  | 1 (on)  | BFG balls fly at half speed (1000 instead of 2000) and pull every player towards them while they fly, by the inverse square law: twice as close = 4 times the pull (875 units/s² at 200 units, about normal gravity; capped at 3000 right next to it; nothing past 1200 units). Strong pulls switch off floor friction so you actually slide in. The shooter only gets pulled 0.6 s after firing. Settings: `BLACKHOLE_*` in `bg_public.h`; code: `G_BlackHolePull()` in `g_missile.c`. |
| Drop all        | `mm_dropall`    | 1 (on)  | When you die you drop every weapon you carry (not just the one in your hand), spread in a circle. Each keeps exactly the ammo you had, so an empty gun is still empty when picked up. Gauntlet, machine gun and grappling hook don't drop (everyone spawns with those). Your personal teleporters drop too, as one pickup carrying all of them. Off = normal Quake 3 (only the weapon in your hand, with default ammo). |
| Gore            | `mm_gore`       | 1 (on)  | Every weapon kills in its own way, and blood acts like a liquid: it flies, splashes, runs down walls, spreads into pools and dries dark. Step in a pool and you leave bloody footprints; stand too close and it lands on your screen. See the list below. `0` = normal Quake 3 blood. |

Type e.g. `mm_mines 0` in the console to turn one off. Switches are saved,
and most take effect the next time you respawn (or type `map_restart`).

## Map Creator: build your own maps in the game

**MAP CREATOR** in the main menu (with Minimods loaded) lets you build maps
from blocks while you walk or fly around them, then play them with others.

1. **NEW MAP**, type a name, press Enter. You start on a floor floating in the sky.
2. Build. Every change is saved by itself (1 second later).
3. Press **P** to test play the map (normal Quake: weapons, damage, pickups),
   and **P** again to go back to building.
4. Later: pick the map in the list and press **BUILD** to keep building or
   **PLAY** to play it. **DELETE** removes it (it asks first).

Controls while building:

| Key | What it does |
|-----|--------------|
| Left click | place the hotbar thing (a see-through green box shows where; red = something's in the way) |
| Right click | remove the block, item or spawn point you aim at |
| Middle click | copy what you aim at into the hotbar slot |
| Mouse wheel or 1-9 | choose a hotbar slot |
| Shift + mouse wheel | make the block taller or flatter |
| E | inventory: every texture, shape, size, block type, item and spawn point |
| R | rotate the block (swap width and depth) |
| Z | undo (up to 256 steps) |
| X | fine grid: blocks snap to 8 units instead of their own size |
| F or double jump | fly on/off (crouch to fly down; land holding crouch to stop flying) |
| P | test play / back to building |

While building you can't be hurt (except by falling out of the world) and
don't pick things up. Blocks come in 38 looks (11 plain colours and 27 Quake 3
textures) and 6 types: normal, ice (slippery), no fall damage (pink glow), and
low, medium and high jump pads (green glow on top). Items: every weapon
(including the minimods ones), ammo, armor, health, powerups and holdables.
**Spawn points** (the face in the hotbar) are where players start; with none,
everyone starts in the middle.

Playing with friends: start your map with BUILD or PLAY, and friends join you
like on any LAN game (`play.bat minimods +connect YOUR_IP`). They don't need
your map file, and in BUILD mode they can build too. Bots can't play these
maps.

Limits: 1024 blocks, 128 items and 32 spawn points per map; the building area
is 8192 x 8192 units and 4096 high.

**Where maps are saved:** `home/minimods/creator/<name>.mcm` (inside this repo
folder). It's a text file you can read, copy to a friend (same folder), or
back up:

```
block <texture> <type> <x> <y> <z> <x size> <y size> <z size>   (x y z = lowest corner, multiples of 8)
item <classname> <x> <y> <z>
spawn <x> <y> <z> <facing angle>
```

If you edit one by hand and a line can't be used, the game says so in the
console and keeps the old file as `<name>.mcm.bak`.

How it works: all maps use one empty sky map (`mm_creator`, made by
`src/maps/mm_creator.py`). The blocks aren't part of the map file: the server
keeps a list of boxes, sends it to everyone in configstrings, and both the
server and the players add the boxes to every collision check (the same math
as the engine's own, so walking, shooting and jumping work as on a real map).
The players draw them as polygons. Code: `game/bg_mc.c` (blocks, textures,
shapes, items, collision), `game/g_mc.c` (server: placing, saving, loading,
creative mode), `cgame/cg_mc.c` (drawing, aiming, keys, hotbar),
`q3_ui/ui_mapcreator.c` (menus and inventory); flying and jump pads are in
`game/bg_pmove.c`. Textures: `src/minimods/scripts/mapcreator.shader`.

## How it's built

The files you edit live in `src/`, and this folder only holds the result:

| Where | What |
|-------|------|
| `src/ioq3/code/` | game code; mini mod changes are marked with `minimods` comments |
| `src/minimods/scripts/minimods.shader` | materials for the mini mods' effects |
| `src/maps/*.py` | maps made from code (compiled by `build.sh`) |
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

## Map: The Very End of Four (`mm_end4`)

An original 4-base map built on the idea of q3tourney6. Pick it under
Multiplayer -> Create Server once the mod is loaded.

- 4 bases in the corners, each with the mine launcher, MIRV, freeze gun and smoke launcher on pillars.
- 4 lower jump-pad platforms between the bases. Their pads go up to both
  neighbouring bases and to the crusher.
- The crusher is in the centre: shoot the red button above it. The item
  under it cycles through every item type.
- Pads on the crusher's corners go to each base. The yellow angled pad on
  each base's inner corner jumps over the crusher to the opposite base.
- **Pink floors never give fall damage.** Every long jump lands on one.
- 2 moving platforms loop around the outside, past the 4 teleporters.

The map is generated by `src/maps/mm_end4.py` and compiled by `src/build.sh`
(the first time, it downloads the map tools into `src/tools/netradiant/`;
needs `7z`: `sudo apt install 7zip`). To change the map, edit the script
and rebuild. To make a pink no-fall-damage floor in your own map, use the
texture `minimods/nofalldamage`.

## Adding items to maps (`maps/<map>.add`)

`src/minimods/maps/q3tourney6.add` puts a freeze gun on pillar A1, a mine launcher on pillar A2, a
MIRV launcher on pillar A3 and a smoke launcher on pillar A4 in each base of q3tourney6. A `.add` file lists extra entities in the same format a map file
uses, so it works for any item or entity:

```
{
"classname" "weapon_mines"
"origin" "214 -688 160"
}
```

- `origin` is x y z. Put the item a little above the surface and it drops
  onto it when the map loads.
- To find a spot, stand there in-game and type `viewpos` in the console.
- Any item name works, e.g. `weapon_rocketlauncher`, `item_quad`, `item_armor_body`.
- The original map file is not changed.
- Run `./src/build.sh` afterwards to pack it into the mod.

## Mine launcher: where the code is

| File (in `src/ioq3/code/`) | Part |
|-----------------------------|------|
| `game/bg_public.h`          | `WP_MINES` and the tuning numbers (`MINE_ARM_TIME`, `MINE_TRIGGER_RADIUS`, `MINE_MAX`, ...) |
| `game/g_missile.c`          | `fire_mine()`; `G_MineLand()` makes it a mine where it hits (called from `G_MissileImpact()`); `G_MineThink()` watches for players |
| `game/g_weapon.c`           | `Weapon_Mines_Fire()` |
| `game/g_client.c`, `game/g_items.c` | spawning with it, or pickup-only when the map has it placed |
| `game/g_spawn.c`            | `G_SpawnExtraEntities()` loads `maps/<map>.add` |
| `cgame/cg_ents.c`           | the blinking red light on an armed mine |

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

## Map: The Very End of You, mirrored (`mm_t6copy`)

id's q3tourney6, rebuilt from your own `game/baseq3/pak0.pk3` by
`src/maps/mm_t6copy.py` (so id's map is never in this repo), mirrored across
the crusher: 4 bases with the crusher in the middle, one crusher button on
each side. Guns (each base has a railgun spot and a rocket launcher spot):

| Base            | Railgun spot    | Rocket spot     |
|-----------------|-----------------|-----------------|
| Original north  | railgun         | rocket launcher |
| Original south  | swap gun        | rocket launcher |
| Mirrored north  | mine launcher   | MIRV            |
| Mirrored south  | railgun         | freeze gun      |

plus the BFG at the crusher, and a smoke launcher on the pillar nearest the
crusher (A4) in every base. `./src/build.sh` writes it to `mods/minimods/zz-t6copy.pk3`, which
is not committed: copy that file to other computers yourself. To change which
guns go where, edit `GUNS` in the script.

## Swap gun: where the code is

- `src/ioq3/code/game/g_weapon.c`: `G_SwapPlaces()` (the swap itself) and
  `Rail_Fire()` (shared by railgun and swap gun). `G_SwapNearMiss()` is the
  bigger hit box; its size is `SWAP_HIT_MARGIN` in `bg_public.h`.
- `g_items.c` (`Pickup_Weapon`): caps it at 50 shots.
- Client side (`cgame/`): purple color in `CG_RailColor()` in `cg_weapons.c`.

## Freeze gun: where the code is

| File (in `src/ioq3/code/`) | Part |
|-----------------------------|------|
| `game/bg_public.h`          | `WP_FREEZE`, `PW_FROZEN` (when the freeze ends) and `FREEZE_TIME`, `FREEZE_FIRE_TIME`, `FREEZE_AMMO` |
| `game/g_weapon.c`           | `Weapon_Freeze_Fire()`, `FreezePattern()` (the shotgun spread), `G_Freeze()` |
| `game/bg_pmove.c`           | frozen players: no input, view held, no friction |
| `game/g_combat.c` (`G_Damage`) | frozen players take no damage or knockback |
| `game/g_active.c`           | frozen players' buttons are ignored on the server too |
| `cgame/`                    | ice shell and held pose (`cg_players.c`), "FROZEN" (`cg_draw.c`), icy pellets (`cg_weapons.c`) |

## Smoke launcher: where the code is

| File (in `src/ioq3/code/`) | Part |
|-----------------------------|------|
| `game/bg_public.h`          | `WP_SMOKE`, `ET_SMOKE` and the settings `SMOKE_TIME`, `SMOKE_RADIUS`, `SMOKE_AMMO`, ... |
| `game/g_weapon.c`           | `Weapon_Smoke_Fire()` (fires a normal grenade) |
| `game/g_missile.c`          | `G_SpawnSmoke()` where it explodes; `G_SmokeBetween()` is what blocks the bots' sight |
| `cgame/cg_smoke.c`          | draws the cloud and the haze |

Quake 3's real fog is built into a map when it's compiled, so a gun can't make
any. The cloud is made of the game's own smoke puffs in the grey of its fog.

It is weapon 15, the last number Quake 3 has room for: another new gun has to
replace one.

## Gore: what each weapon does, and where the code is

| Killed by | What happens |
|-----------|--------------|
| Railgun | a spray out of the back, and a big stain that runs down the wall behind |
| Shotgun | a wide spray of small drops |
| Gauntlet | a cut artery: blood keeps spurting with the heartbeat |
| Lightning gun | no blood: a black, smoking corpse (or black pieces) |
| Plasma gun | the body melts flat into a puddle |
| Rockets, grenades and other explosions | twice the pieces, some of them burning |
| BFG | the pieces are sucked back to one point, then burst |
| Falling, crushing, telefrag | a huge splat |
| Anything else | spurts, then a growing pool |

Black hole BFG balls also pull in pieces and blood that are lying around.

| File (in `src/ioq3/code/`) | Part |
|-----------------------------|------|
| `cgame/cg_gore.c`           | everything you see; the settings are at the top |
| `cgame/cg_event.c`, `cg_effects.c`, `cg_localents.c`, `cg_players.c` | call it for deaths, hits, flying pieces and corpses |
| `game/g_combat.c`           | tells the players what killed someone (`generic1`) |

It is only drawn on your own screen, so each player can switch it on or off.
Quake 3's own `com_blood 0` turns it off too, and `cg_gibs 0` leaves out the
flying pieces.

## Drop all: where the code is

`TossClientItems()` in `src/ioq3/code/game/g_combat.c`. A dropped gun's ammo is
stored in the item's `count` (`-1` = no ammo), which `Pickup_Weapon()` in
`g_items.c` gives to whoever picks it up.
