# Slag Works

A foundry with machines that kill, for the map `slag_works`. Normal Quake 3 guns and
rules, plus the gore of Shattered Void. New guns and rules for this map go in here, and
don't touch Shattered Void.

**Play it:** Multiplayer > Create, pick SLAG_WORKS. The game changes to this mod by
itself. (Or `./play.sh slagworks +map slag_works`.)

## The machines

| Machine | What it does |
|---|---|
| Conveyor belts | Carry you (and bodies, and dropped guns) at 200 units a second; you run at 320. Both end in a furnace. Jump off and you keep the speed. |
| Presses | Three over each belt, one after the other, and a big one in the south room. Anyone below is dead, whatever their armour. |
| Ladles | Pour molten metal on the mega health in the middle and on the rocket launcher in the north room. They hiss a second before. |
| Molten metal | The pool in the middle, the ends of the belts, the vat in the north room. |

## Where things are

| Thing | Place |
|---|---|
| Mega health | the island in the middle, below the ladle |
| Quad damage | north belt, below the middle press |
| Red armour | south room, below the big press |
| Yellow armour | south belt below the middle press, and up on the east and west balconies |
| Rocket launcher | north room, in the vat |
| Plasma gun | south room |
| Railgun / lightning gun | west / east bridge |
| Shotgun, grenade launcher | on the floor and on the walkways |

## Settings

`mm_gore 0` = normal Quake 3 blood.

## For changing it

- Code: `src/slagworks/code/` (all of Quake 3's game code; only the changed places say
  `slagworks`). The machines: `game/g_foundry.c`. `cg_gore.c`, `g_live.c` and `ui_modswitch.c` come
  from `src/ioq3/code/`, so a change there changes both mods.
- Map: `src/slagworks/maps/slag_works.py`. Pictures and sounds:
  `src/slagworks/tools/make_assets.py`.
- `./src/build.sh` builds both mods.
- Our server runs a match of it too: `./src/server/update.sh u1 slagworks "what's new"`.
