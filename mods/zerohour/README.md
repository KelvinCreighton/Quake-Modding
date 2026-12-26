# Zero Hour

A clock tower that runs a neon city, at night, in the rain. The whole map (`zero_hour`)
is a working clock: you walk on its gears, and it doesn't stop for you. Quake 3's own guns
and three new ones.

**Play it:** Multiplayer > Create, pick ZERO_HOUR. The game changes to this mod by
itself. (Or `./play.sh zerohour +map zero_hour`.)

## The tower, from the bottom to the top

| Place | What's there |
|---|---|
| The pit | A pendulum that cuts you in two; stand on its plate and it takes you to two ledges (red armour, regeneration). Three hammers, with things to take below them. |
| The gear hall | Five big gears are the floor. They carry you, the guns lie on them. Where the teeth meet (red glow, sparks) you get ground up: jump over it. In the middle, in a cage that turns: the haste. |
| The dial | A walkway round the hall, a bridge that turns, the time bubble in the middle. Doors lead to a balcony round the tower. |
| The clock face | The hands are outside, over the void, and you can walk on them. They show real time: the long one goes round once until the clock strikes, the short one once in a match (15 minutes without a time limit). On the step at IX lies the quad damage: take the stairs at the edge of the balcony (there are some to the III too), or ride a hand up. |
| The roof | The bell, and a railgun on top of it. Hit the bell and time stops (below). |
| The void | Six neon rings hang below the tower. Fall through one and it throws you back up (the amber one, below the clock face, up to the roof). Miss them and you're dead. |

## The clock

- **Axles that glow** each drive a part of the clock: the gears (in the middle of the
  pit), the lifts (east wall of the hall), the pendulum and hammers (west wall of the pit), the
  bridge (it hangs above the middle). Shoot one until it breaks (45 damage: one rocket) and all it drives stops.
  The top of the screen says what stands still.
- **It starts again** when somebody shoots the red axle (100 damage), or after 25 seconds, when
  a drone has mended it. Whoever is between the teeth then dies, and it's the kill of who started it.
- **Every 3 minutes the clock strikes.** You see it coming (top of the screen): it gets darker, lightning,
  and then time nearly stands still for a second. The first toll blows everybody off the roof and lifts who stands
  on the ground, two more follow, and the machines run wild for 6 seconds. Everything turns the other way, and of the two vaults in the north wall of the hall
  (mega health, red armour) one closes and the other opens.
  A vault that's shut lets nobody in, but you can always walk out.
- **Hit the bell on the roof** and the clock stops for 10 seconds: gears, lifts, the countdown and the time of
  the match. Players and shots go on. You land in the pit yourself. After that the bell rests for 20 seconds, and it
  doesn't work right before and after a strike.
- **Jump pads and rings** aim for you: they land you on the spot, whichever key you hold.

## The new guns

| Gun | Key | What it does |
|---|---|---|
| Rewind gun | `g` | Who you hit goes back to where they were 3 seconds ago, with little damage. If the clock kills them there within 4 seconds, or they fall, it's your kill. |
| Cog launcher | `h` | A saw blade that rolls along the floor, up walls and through people. Roll it between two gears and it gets stuck: they stop for 6 seconds, and what happens when they start again is yours. |
| Time bubble | `j` | A dome of slow time, 8 seconds. Players and rockets in it go at a third of their speed or less. You too. |

The keys can be changed in Setup > Controls > Shoot. Bots use the first two.

## Bots

Everybody in the match can add bots and take them out again, also on our server: Esc > Add Bots, Remove Bots
(or `addbot sarge 3` in the console). At most 8, and 4 places stay free for people. The other mods have this too.

## Gore

As in the other mods, and here everybody turns out to be half hologram: who dies flickers and
falls apart in colours for a moment. The gears press you flat and carry the pieces and
the blood round, and so does the pendulum.

## Settings

`mm_gore 0` = normal Quake 3 blood.

## For changing it

- Code: `src/zerohour/code/` (all of Quake 3's game code; only the changed places say
  `zerohour`). The clock: `game/g_clock.c`. The guns: `game/g_clockguns.c`. What they look
  like, the rain and the display: `cgame/cg_clock.c`. `cg_gore.c` (the parts with `GORE_CLOCK` are only
  for this mod), `g_live.c` and `ui_modswitch.c` come from `src/ioq3/code/`.
- Map: `src/zerohour/maps/zero_hour.py`. The bots get a map of their own, in which nothing
  turns. Pictures, sounds and models: `src/zerohour/tools/make_assets.py`.
- For testing, in the console of the server: `clockstrike` (strikes in 10 seconds), `clockbreak 0` to `3`
  (breaks or mends an axle), `clockbell` (rings the bell).
- `./src/build.sh` builds all the mods. Our server: `./src/server/update.sh u1 zerohour "what's new"`.
