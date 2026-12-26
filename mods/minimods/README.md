# Minimods

A collection of small mods that run together. Each one has its own on/off
setting (a *cvar*) that you can change in the console (press `~`).

```
./play.sh
```

(Windows: `play.bat`.) It starts in the main menu with the mod loaded.

| Mini mod        | Switch          | Default | What it does |
|-----------------|-----------------|---------|--------------|
| Spiders         | `mm_spiders`    | 1 (on)  | When a piece of the map breaks off, a mechanical spider sometimes crawls out of the hole: a chance of 5% per piece, at least 2.5 seconds apart and at most 8 at a time. It crawls over floors, walls and ceilings to whoever is nearest, a little slower than you run, then leaps and explodes with half the damage of a mine (`SPIDER_DAMAGE`, 50 at most). It needs 3 seconds to push itself out, with its red eyes first: until then it can't hurt anyone or be hit, so run. Keep moving and the leap misses. One shot, or an explosion close to it, blows it up. If it has not got anyone 10 seconds after that, it explodes. They are nobody's: they hunt everyone. Only on maps that can break. All numbers are `SPIDER_*` in `bg_public.h`; the code is `game/g_spider.c` and `cgame/cg_spider.c`, the model and sounds are made by `src/tools/make_spider.py`. |
| Mine launcher   | `mm_mines`      | 1 (on)  | A grenade launcher (weapon 11, key `g`) whose grenades become land mines. A mine sticks wherever it first hits: floor, wall or ceiling, no bouncing (it does bounce off players). 1 second later it arms (a blinking red light) and then explodes like a grenade when anyone, you included, comes within 96 units in sight of it. Shooting a mine with anything, or an explosion near it, sets it off too, so mines chain. You can have 10 out: firing an 11th removes your oldest. They disappear after 2 minutes. 10 shots per pickup. On maps where it's placed as a pickup (see `src/minimods/maps/`), that's the only way to get it. On other maps everyone spawns with it. |
| MIRV launcher   | `mm_mirv`       | 1 (on)  | A glowing orange rocket launcher (weapon 12, key `h`). Its rocket flies in a shallow arc and splits into 36 small rockets that pop up and rain down in steep arcs. You can have as many in the air as you like: each press of the **zoom key** splits your oldest one ("ZOOM TO SPLIT (3)" shows how many are waiting; zoom only zooms when none are in the air). They also split by themselves after 1.5 seconds. One that hits something before that just explodes, without the small rockets. 5 shots per pickup. Same pickup/spawn rules as the mine launcher. |
| Swap gun        | `mm_swap`       | 1 (on)  | A purple railgun (weapon 13, key `j`): like the railgun, but twice as fast (a shot every 0.75 seconds) and with a much thicker beam (`SWAP_BEAM_WIDTH` in `cg_weapons.c`). Instead of doing damage you completely swap with the first player you hit: position, view direction, speed, crouch and everything you carry (guns, ammo, personal teleporters, armor, power-ups; not health). So they get your swap gun, and you get what they had. Holds 50 shots, and picking up another never gives more than 50. It is a bit forgiving: a beam that passes within 10 units of a player still hits. It shoots through everything: walls, floors, doors, corpses. While you hold it, players glow purple right through walls, floors and smoke (not invisible ones). Its pickup is back after 2 seconds instead of 5. Same pickup/spawn rules as the mine launcher. |
| Freeze gun      | `mm_freeze`     | 1 (on)  | An icy shotgun (weapon 14, key `k`): shotgun spread and fire rate, no damage. Every player a pellet hits is frozen in ice for 1 second: they keep sliding or flying with the speed they had (no friction, gravity still pulls) and can't move, jump, turn, shoot, switch weapons or use items. Their screen turns blue and ices over from the edges, then melts when they thaw (`CG_DrawFrost()` in `cgame/cg_draw.c`). While frozen nothing can hurt or push them: no damage, no knockback, no black-hole pull, no swapping, no refreezing, and they don't set off mines. Only the map itself still counts (falling into the void, lava, crushers). 10 shots per pickup. Same pickup/spawn rules as the mine launcher. |
| Smoke launcher  | `mm_smoke`      | 1 (on)  | Like the grenade launcher (weapon 15, key `l`), but it fires 4 shots a second, and the grenades do no damage and don't push anyone. They go off on the first thing they touch instead of bouncing around, and leave a thick cloud of grey smoke that lasts 15 seconds and reaches about 200 units. It hides players, their crosshair names too, and hazes your view while you stand in it. Bots can't see through it either. 20 shots per pickup. Same pickup/spawn rules as the mine launcher. |
| Swing grapple   | (always on)     |         | Quake's unused grappling hook (weapon 10, key `0`), turned into a swinging rope. Hold fire: a web strand shoots out and sticks to the wall, floor, ceiling or moving platform you aim at (up to 2000 units away; not to the sky). It tugs you off your feet and then you swing; the movement keys push you along. Let go of fire (or change weapon) and you fly on with the speed you had. It also catches players, even if you miss by a bit (`SWING_CATCH`): they're jerked off their feet and reeled in until they're right in front of you, while you can walk about, and they can't get away until you let go, they die or they teleport (`SWING_REEL`, `G_HookPullPlayer()` in `game/g_weapon.c`). No ammo needed. Only as a pickup, on `mm_t6copy`. Tuning: `SWING_*` in `game/bg_public.h`, code: `PM_SwingMove()` in `game/bg_pmove.c`. |
| Stacking teleporters | (always on) | | You can pick up more personal teleporters while holding one; each use ("use item" key, normally Enter) spends one ("x3" next to the icon shows how many). To make everyone spawn with some: `SPAWN_TELEPORTS` in `bg_public.h`. |
| BFG recoil      | (always on)     |         | Every BFG shot pushes you backwards and jerks your view up (your aim doesn't move). In the air you fly back further, and shooting down lifts you a bit. Tuning: `BFG_RECOIL*` in `bg_public.h`. |
| Fast rockets    | (always on)     |         | The rocket launcher fires a rocket every 0.36 seconds, 2.25 times as fast as in Quake 3 (`ROCKET_FIRE_TIME` in `bg_public.h`). |
| Guided rockets  | `mm_guided`     | 1 (on)  | Your rocket launcher rockets steer to where you point the mouse, all of them at once. They turn gradually (at most 150 degrees per second), so they lag behind the mouse, then follow the line you are pointing along. They fly straight on while you are dead or frozen. MIRV rockets are not guided. Tuning: `GUIDED_*` in `game/bg_public.h`, code: `G_GuideRocket()` in `game/g_missile.c`. |
| Black hole BFG  | `mm_blackhole`  | 1 (on)  | BFG balls fly at half speed (1000 instead of 2000) and pull every player towards them while they fly, by the inverse square law: twice as close = 4 times the pull (875 units/s² at 200 units, about normal gravity; capped at 3000 right next to it; nothing past 1200 units). Strong pulls switch off floor friction so you actually slide in. The shooter only gets pulled 0.6 s after firing. **Crouch** (`c`) to brace yourself: only half the pull, but you move at a quarter of running speed, turn slowly (`CROUCH_TURN` in `bg_public.h`, 35% mouse speed) and can't shoot (also when there's no black hole around). You can only crouch on the ground and while you're not shooting. It works in the air too. Falling and jumping stay normal, and bots don't use it. Setting: `BRACE_PULL`. Settings: `BLACKHOLE_*` in `bg_public.h`; code: `G_BlackHolePull()` in `g_missile.c`. |
| Drop all        | `mm_dropall`    | 1 (on)  | When you die you drop every weapon you carry (not just the one in your hand), spread in a circle. Each keeps exactly the ammo you had; guns without ammo are not dropped. Gauntlet and machine gun don't drop (everyone spawns with those). Your personal teleporters drop too, as one pickup carrying all of them. Off = normal Quake 3 (only the weapon in your hand, with default ammo). |
| Gore            | `mm_gore`       | 1 (on)  | Every weapon kills in its own way, and blood acts like a liquid: it flies, splashes, runs down walls, spreads into pools and dries dark. Step in a pool and you leave bloody footprints; stand too close and it lands on your screen. See the list below. `0` = normal Quake 3 blood. |

Type e.g. `mm_mines 0` in the console to turn one off. Switches are saved,
and most take effect the next time you respawn (or type `map_restart`).

## How it's built

The files you edit live in `src/`, and this folder only holds the result:

| Where | What |
|-------|------|
| `src/ioq3/code/` | game code; mini mod changes are marked with `minimods` comments |
| `src/minimods/scripts/minimods.shader` | materials for the mini mods' effects |
| `src/minimods/maps/<map>.add` | extra items added to maps (see below) |
| `mods/minimods/minimods.pk3` | **built** by `./src/build.sh`: the compiled code plus everything in `src/minimods/` |
| `mods/minimods/autoexec.cfg` | settings run when the mod loads (must stay outside the .pk3) |
| `src/ioq3/code/q3_ui/ui_controls2.c` | the CONTROLS menu, with the keys of the new guns (SHOOT section). First-time keys: `Controls_FirstBinds()` |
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

- 4 bases in the corners, each with the mine launcher, MIRV, freeze gun and smoke launcher on the floor between the pillars.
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

`src/minimods/maps/q3tourney6.add` puts a freeze gun, mine launcher, MIRV launcher and smoke launcher
on the floor between the pillars in each base of q3tourney6. A `.add` file lists extra entities in the same format a map file
uses, so it works for any item or entity:

```
{
"classname" "weapon_mines"
"origin" "326 -688 24"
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
each side. Positions are named by row and gap between pillars (1 = west):
A (back wall), B, C (front) on the north platform; D (front), E, F (back wall)
on the south one.

Every kind of gun has its own part of the map, and every gun its own fixed spot:

| Theme      | Where                              | Guns                                                          |
|------------|------------------------------------|---------------------------------------------------------------|
| Explosives | ends of each base                  | rocket launcher (C7, D1), MIRV launcher (C1, D7)              |
| Aiming     | middle of each base                | railgun (C3, C5, D3, D5)                                      |
| Gadgets    | lower level under each base (G, H) | in a W round the middle: swing grapple, freeze gun, swap gun, smoke launcher, mine launcher; spots: `LOWER_XY` |
| Special    | on the crusher                     | BFG / lightning gun (take turns, `CRUSHER` in the script)     |

**Adding a gun:** put its name at the end of a theme in `THEMES` in the script. It
gets the next free spot of that theme on both bases. When a theme is full, its last guns
take turns. If a gun is in no theme, `./src/build.sh` stops and names it.

Under each base is a lower level, as high as id's platforms with the
jump pads in the middle. It sticks out 416 units behind the base, so you can drop onto it from above. You can walk from one to the other, and the pads bring
you up again. A railing runs round the open edges: walking into it stops you, a jump
gets you over it (`lower_levels()`, `RAIL_HEIGHT` in the script).

On each side two moving platforms run next to each other, always at opposite
ends, so there's one to step on every 6 seconds. Landings at both ends reach
both of them. Each is as big as id's one, 128 by 192; the room halfway moved outward to
make space (`base_platform()`, `second_platforms()`, `room_out()` in the script.)

They run between two walls, open at the top, with a gap at
each end where you get on. Halfway is a walled room with the teleporter and a spot that takes
turns between the mega health (next item 35 seconds after somebody takes it) and quad
damage (120 seconds; your guns hurt players 3 times as much and break 3 times as much of the map).
Nobody can stand on the walls: you slide off (`textures/minimods/slideroof` and
`PM_SlideTip()`). The bottom is open: miss the platform and you fall. It's built by
`tunnel()` in the script.

There is also the BFG on the crusher. There is no ammo on the floor; A1, A7, F1 and F7 have
health. A spot can also hold several guns that take turns (the crusher does): each spot has its own shuffled list with
every gun in it 3 times (`GUN_SLOTS` in `bg_public.h`), goes through it one respawn at
a time, then shuffles a new list. Any map or `.add` file can do this: give a weapon
the key `"guns" "weapon_a weapon_b ..."` (up to 8), or any other item the key
`"items" "item_a item_b ..."`. Code: `G_NextSpotGun()` in
`g_items.c`. `./src/build.sh` writes it to `mods/minimods/zz-t6copy.pk3`, which
is not committed: copy that file to other computers yourself. To change which
guns go where, edit `THEMES` in the script (`MEGA` for the walled rooms).

## Portals on the lower levels

Under the back edge of each base, on the lower level, is a teleporter to the lower level of
the other base, like the ones in q3ctf4 (blue in the south, red in the north). They can't break. Code:
`portals()` in `src/maps/mm_t6copy.py`.

Behind each portal is a spot that takes turns between a medkit (the syringe: carry it, and use
it with the "use item" key to get back to full health) and haste (`BACK` in the script), with a
health on either side of it.

## Breakable map: explosions

Explosions break the map too. In % of what the lightning gun breaks in a second (about 100
pieces): rockets, mines and spiders 3.125, the MIRV 3.125 where it splits and 0.625 for each
small rocket, the BFG 1.25 (parts of a piece are a chance of one). 3 times that with quad damage (`BREAK_QUAD`). Settings: `*_BREAK` in `game/bg_public.h`,
code: `G_BreakBlast()` in `game/g_break.c`.

## Breakable map: the lightning gun

On `mm_t6copy` the lightning gun breaks the map where it hits: pillars, floors, walls,
railings, lamps. What isn't connected to the rest any more falls down (cut through a
pillar and its top tips over), hurts whoever is under it and shatters. Moving platforms,
the crusher, buttons, doors and the two skull lights can't break. A jump pad that has
lost a third of its surface doesn't work until it's repaired. The gun reaches across the
whole map (`LIGHTNING_RANGE`), and every hit breaks up to 5 pieces (`BREAK_EXTRA`,
`BREAK_SPREAD` in `game/g_break.c`). `mm_break 0` turns it all off.

The skull lights next to the crusher repair the map with green lasers from their eyes,
piece by piece, starting 10 seconds after a section was last hit (`mm_repairwait`, in
seconds, 0 = they never repair). They don't build right next to a player, so nobody gets
locked in. Jump pads go first: those that stopped working, then those that are only damaged (flat, ramp or slanted),
then the rest of the map (`G_BreakToFixPads()`). The two work in different places (`BREAK_APART` in `game/g_break.c`); when only
one spot is broken, they start at opposite ends of it. Speed: `SKULL_FIX` in `game/g_skull.c`.
A laser heals the players within 100 units of it (`SKULL_WIDE`): 50 health per second, up to
100 (`SKULL_HEAL`).

At most 72 of the 185 sections can be broken at the same
time; after that the one left alone for longest is repaired.

How it works: Quake can't change a map, but it can hide a "brush entity".

- `src/maps/breakable.py` cuts everything solid into sections, each a `func_breakchunk`.
  (Only the sky is left for the map compiler, so that is much quicker too. The bots'
  navigation is made from a second version in one piece, see `navigation()` in `src/build.sh`.)
- `src/tools/shatter.cpp` divides the sections into 28000 irregular pieces, with
  the light and textures from the finished map, and works out which ones touch.
- `src/tools/make_break_shaders.py` makes the textures for them.
- `game/bg_break.c`: loading the pieces and bumping into them (server and players).
  `game/g_break.c`: what breaks and falls (`BREAK_...` settings). `trap_Trace()` is
  there too: to the rest of the game, all of this is still just "the world".
- `cgame/cg_break.c`: drawing it, flying shards, falling parts, and bullet holes and blood
  on it (the engine only does those on the part of a map that can't break).
- `game/g_skull.c` and `cgame/cg_skull.c`: the skulls. `mm_t6copy.py` takes id's lamp out of
  the map (`skull.dat`) and says where they are (`SKULLS`).
- Sounds: `src/tools/make_break_sounds.py`.

A section has a config string with its state (`CS_BREAK`), so players who join later, or a
live update, see the same holes. Another map can use this too: call `breakable()`
at the end of its script like `mm_t6copy.py` does.

## Swap gun: where the code is

- `src/ioq3/code/game/g_weapon.c`: `G_SwapPlaces()` (the swap itself), `G_SwapInventory()` and
  `Rail_Fire()` (shared by railgun and swap gun). `G_SwapNearMiss()` is the
  bigger hit box; its size is `SWAP_HIT_MARGIN` in `bg_public.h`.
- `G_SwapThroughWall()` lets it through walls and floors; `SWAP_WALL_DEPTH` is how thick
  they may be (0 = off).
- `g_items.c` (`Pickup_Weapon`): caps it at 50 shots, and `SWAP_RESPAWN` seconds until it's back.
- Seeing through walls: `CG_AddSwapSight()` in `cg_players.c` draws the glow, `G_SwapSight()` in
  `g_main.c` makes the server send players who are out of sight.
- Client side (`cgame/`): purple color in `CG_RailColor()` in `cg_weapons.c`.

## Freeze gun: ice on the map

A pellet that hits the map instead of a player leaves a patch of ice that creeps outward: on
floors, walls and ceilings, and on the moving platforms (it moves along). Crystals rise where its
edge comes, icicles on walls and ceilings, and they splinter when somebody runs through them.
Keep shooting at the same place and the patch gets wider. It melts 20 seconds after the last
hit, and goes when that part of the map breaks off.

Ice on the floor is slippery for everyone: you can hardly stop or turn (`ICE_FRICTION` and
`ICE_ACCELERATE` in `game/bg_public.h`). Where the ice is and its sizes: `game/bg_ice.c` and
`bg_ice.h`, used by the server and by everyone's game; `cgame/cg_ice.c` draws it. The picture
and the sounds are made by `src/tools/make_ice.py`.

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
| `game/bg_public.h`          | `WP_SMOKE`, `ET_SMOKE` and the settings `SMOKE_TIME`, `SMOKE_RADIUS`, `SMOKE_AMMO`, `SMOKE_DAMAGE`, ... |
| `game/g_weapon.c`           | `Weapon_Smoke_Fire()` (a grenade that doesn't bounce) |
| `game/g_missile.c`          | `G_SpawnSmoke()` where it explodes; `G_SmokeBetween()` is what blocks the bots' sight |
| `cgame/cg_smoke.c`          | draws the cloud and the haze |

Quake 3's real fog is built into a map when it's compiled, so a gun can't make
any. The cloud is made of the game's own smoke puffs in the grey of its fog.

It is weapon 15, the last number Quake 3 has room for: another new gun has to
replace one.

## Gore: what each weapon does, and where the code is

| Killed by | What happens |
|-----------|--------------|
| Railgun | a spray out of the back, a big stain that runs down the wall behind, and their heart nailed to that wall, still beating. Hit hard enough, the spine is pulled out with the skull still on it |
| Shotgun | a wide spray of small drops and lumps of meat; the heart, a hand and strings of guts fall out |
| Gauntlet | cuts their head off (it's really their head); the body keeps spurting with the heartbeat, and a piece of spine comes along |
| Lightning gun | no blood: you see their skeleton flash right through them, the body turns black and crumbles to ash, and burnt bones are left |
| Plasma gun | the body steams, bubbles and melts off its skeleton into a puddle |
| Rockets, grenades, mines, MIRV | pieces everywhere, some of them burning, a red mist, and then it rains blood. About half the time only the flesh is blown off: the skeleton stays standing, looks down at itself, looks at you, drops its jaw and falls apart |
| BFG | the pieces are sucked back to one point, then burst in a flat ring, and a ball of meat and bones drops out |
| Falling, crushing, telefrag | a huge star-shaped splat |
| Anything, within 2.5 seconds of being frozen by the freeze gun | shatters into splinters of ice, with the bones and organs between them |
| Anything else | spurts, then a growing pool; the eyes and the jaw come off |

Also: pieces that hit a wall can stick, then slide down and leave a smear. Hearts
keep beating and squirting, slower and slower. Loose eyes look at you; walk over
one and it pops. Run into heads, bones and pieces on the floor to kick them around. Whoever loses health
drips for 5 seconds, so you can follow the trail. Black hole BFG balls pull in
pieces and blood that are lying around.

### Everybody dies as what they are

| Who | Blood | Inside |
|---|---|---|
| Humans (Sarge, Lucy, Doom, ...) | red | meat and bones |
| Keel, Anarki, TankJr, Visor | red with oil, sparks | meat, metal bones, cables |
| Orbb | eye jelly and oil, sparks | metal and cables, no skeleton |
| Bones | none, only dust | he *is* the skeleton: falls apart |
| Klesk | orange | orange meat |
| Sorlag | green | green meat |
| Uriel | black, with embers | dark meat |
| Cadavre (a Biker skin) | old and brown | rotten meat |

To change who is what: `speciesOf`, `species` and `bloodColor` in `cg_gore.c`.
Whoever is blown up comes apart into pieces of their own body, in their own skin.
`src/tools/make_body_parts.py` cuts those from id's player models, so they are only in
`zz-t6copy.pk3` (never committed; players get it from the server). Without that file you
see Quake 3's normal gibs, in the right colour.

Too much, or too slow on an old computer? `GORE_AMOUNT` at the top of
`cg_gore.c` is how much there is of everything (now 3; 1 = a third of that).

| File (in `src/ioq3/code/`) | Part |
|-----------------------------|------|
| `cgame/cg_gore.c`           | everything you see; the settings are at the top |
| `cgame/cg_event.c`, `cg_effects.c`, `cg_localents.c`, `cg_players.c` | call it for deaths, hits, flying pieces and corpses |
| `src/tools/make_gore_models.py` (not in `code/`) | makes the skeleton, heart, eye, ... in `src/minimods/models/gore/`. Our own, nothing from id's files |
| `game/g_combat.c`           | tells the players what killed someone (`generic1`) |

It is only drawn on your own screen, so each player can switch it on or off.
Quake 3's own `com_blood 0` turns it off too, and `cg_gibs 0` leaves out the
flying pieces.

## Drop all: where the code is

`TossClientItems()` in `src/ioq3/code/game/g_combat.c`. A dropped gun's ammo is
stored in the item's `count` (`-1` = no ammo), which `Pickup_Weapon()` in
`g_items.c` gives to whoever picks it up.
