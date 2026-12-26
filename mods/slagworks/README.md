# Slag Works

A foundry with machines that kill, for the map `slag_works`. Quake 3's own guns
and two new ones
and the smoke launcher of Shattered Void, plus gore with molten metal. New guns and rules for this map go in here, and
don't touch Shattered Void.

**Play it:** Multiplayer > Create, pick SLAG_WORKS. The game changes to this mod by
itself. (Or `./play.sh slagworks +map slag_works`.)

## The machines

| Machine | What it does |
|---|---|
| Conveyor belts | Carry you (and bodies, and dropped guns) at 200 units a second; you run at 320. Both end in a furnace. Jump off and you keep the speed. |
| Presses | Three over each belt, one after the other, and a big one in the south room. Anyone below is dead, whatever their armour. |
| Ladles | Pour molten metal on the mega health in the middle and on the rocket launcher in the north room. Two flaps below them swing open a second and a half before, with a hiss and a few drops. Then it takes about a second to come down. |
| Molten metal | The pool in the middle, the ends of the belts, the vat in the north room. To get out, hold jump to come up and walk against the edge: you climb out. Without the battle suit you rarely live that long. |

## The new guns

| Gun | Key | What it does |
|---|---|---|
| Slag MIRV | `g` | A shell that bursts when it hits something, after a second and a half, or when you press zoom (right mouse button). Molten metal flies everywhere: it sets players on fire for 2 seconds and leaves puddles that burn everybody (you too) for 8 seconds and then cool. On a belt they ride along. 5 shots per pickup, 25 at most. |
| Magnet gun | `h` | Hold fire to grab the nearest thing you aim at: a player, a body, a dropped gun, or somebody's rocket, grenade or BFG ball. Let go to throw it. With nobody there, everything metal in front of you that you can use flies to you: armour, shards, guns and ammo. (If you let go halfway, it goes back to its spot after 5 seconds.) A player slips away after 3 seconds. If they die in the metal, below a press or from the fall within 4 seconds, it's your kill. |
| Smoke launcher | `j` | Smoke for 15 seconds. No damage. Bots can't see through it either. |

The keys can be changed in Setup > Controls > Shoot. Bots use the slag MIRV, not the magnet.

## Where things are

| Thing | Place |
|---|---|
| Mega health, battle suit | the island in the middle, below the ladle. They take turns, 40 seconds after the last one was taken. The suit lasts 30 seconds, and molten metal does nothing to you in it: not the pools, not the ladles, not the slag MIRV. |
| Quad damage | north belt, below the middle press |
| Red armour | south room, below the big press |
| Yellow armour | south belt below the middle press, and up on the east and west balconies |
| Rocket launcher | north room, in the vat |
| Plasma gun | south room |
| Railgun / lightning gun | west / east bridge |
| Slag MIRV / magnet gun | between the pool and the south / north belt |
| Smoke launcher | east and west wall, below the balconies |
| Shotgun, grenade launcher | on the floor and on the walkways |

## Gore

As in Shattered Void, and molten metal has its own: bodies glow and turn black in a hot
puddle, float on a pool, burn to the bones and sink, and pieces flare up when they fall in.
The presses squash you flat: blood shoots out at the sides, the press drips on its way up, and
what is left of you rides the belt into the fire. If it is you, the camera steps aside so you see it.

## Settings

`mm_gore 0` = normal Quake 3 blood.

## For changing it

- Code: `src/slagworks/code/` (all of Quake 3's game code; only the changed places say
  `slagworks`). The machines: `game/g_foundry.c`. The new guns: `game/g_slagguns.c`,
  and what they and the ladles look like: `cgame/cg_slagguns.c`. `cg_gore.c` (the parts with `GORE_LAVA` are only for this mod), `cg_smoke.c`, `g_live.c` and `ui_modswitch.c` come
  from `src/ioq3/code/`, so a change there changes both mods.
- Map: `src/slagworks/maps/slag_works.py`. Pictures and sounds:
  `src/slagworks/tools/make_assets.py`.
- `./src/build.sh` builds both mods.
- Our server runs a match of it too: `./src/server/update.sh u1 slagworks "what's new"`.
