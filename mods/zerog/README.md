# Zero G

A space station where every wall can be a floor. The whole map (`zero_g`) is about which way
is down: you always feel upright yourself, but you see the others run along the walls and
over the ceiling. Quake 3's own guns and three new ones.

**Play it:** Multiplayer > Create, pick ZERO_G. The game changes to this mod by
itself. (Or `./play.sh zerog +map zero_g`.)

## Which way is down

- **Follow the arrows.** Where glowing arrows run up a curve, keep walking: the wall becomes the
  floor. Your view leans over bit by bit along with the curve, but looking up is yours: move the
  mouse up as you walk up the wall.
- **Every direction has its own colour**, on lines, arrows and lamps. The rim of your screen
  has the colour of your own floor.
- **Gravity belongs to the place.** Jump far enough and you land on another floor. Rockets fly
  straight; grenades, blood, bodies and dropped guns fall the way of the place they're in.
- The windows don't break. You can look and walk on them, but not shoot through.

## The station

| Place | What's there |
|---|---|
| The core | A big room with six floors, one on each side, and a different gun on each. In the middle nothing has weight: there floats the quad damage. The round white pads shoot you across to the opposite floor. |
| The ring | A corridor right round the core. Run straight on and you pass over the ceiling and come back. Lifts go up into the core, holes with striped edges drop you down from it. Two anchor rifles, armour. |
| The shaft | A long fall that turns over every 20 seconds. The lamps and arrows show which way it falls, and blink before it turns. |
| The reactor | Shoot its glowing heart and the gravity of the whole core turns for 15 seconds, for everybody. The colour it has when you hit it is the way the core will fall. After that it rests for 35 seconds. |
| The hull | Outside, among the stars, through the striped hatches of the ring. You stick to it on all sides. Mega health, railgun, haste and regeneration. Jump too far off and you drift away: after 5 seconds you're dead. |

## The new guns

| Gun | Key | What it does |
|---|---|---|
| Flip gun | `g` | Who you hit falls the other way for 3 seconds. Shoot your own feet and you go up yourself. |
| Gravity well | `h` | A grenade that opens a hole. It pulls players, rockets and pieces in for 2.6 seconds, and then it bursts. |
| Anchor rifle | `j` | Hits at once, at any distance. Who's hit is four times as heavy for 2.5 seconds: slow, no jumping, and out of the air they come down hard. |

If somebody drifts into space because of your gun, it's your kill. The keys can be changed in Setup > Controls > Shoot.

## Bots

They walk on walls too, use the lifts, go outside and shoot the reactor. Everybody in the match can add
and remove them: Esc > Add Bots, Remove Bots (or `addbot sarge 3` in the console).

## Settings

- `zg_roll 350` = how long your view takes to roll over when you fall into another gravity, in milliseconds. If it makes you
  dizzy, try `0` (at once) or `700` (slow).
- `mm_gore 0` = normal Quake 3 blood. Otherwise blood falls to the floor of whoever loses it, and
  where nothing has weight it floats.

## For changing it

- Code: `src/zerog/code/` (all of Quake 3's game code; only the changed places say
  `zerog`). Gravity, for the server and the players alike: `game/bg_gravity.c`. The zones and the
  reactor: `game/g_zerog.c`. The guns: `game/g_gravguns.c`. The bots' own way of finding their way
  (Quake's bots can't walk on walls): `game/g_gravbot.c`. What it looks like: `cgame/cg_zerog.c`.
  `cg_gore.c`, `g_live.c` and `ui_modswitch.c` come from `src/ioq3/code/`.
- Map: `src/zerog/maps/zero_g.py`. Pictures, sounds and models: `src/zerog/tools/make_assets.py`.
- What's up for a player leans over along a curve (`BG_Frame`); the direction they fall is always one
  of six (`STAT_DOWN`). Aim, view, guns and bodies all use the first, boxes and steps the second.
- For testing, `zg_watch 1` prints every picture (eye, view, speed). In the console of the server: `gravput PLAYER X Y Z YAW PITCH` (puts somebody there),
  `gravturn 0` to `5` (turns the core), `gravplayers` (where is everybody, and which way is down).
- `./src/build.sh` builds all the mods. Our server: `./src/server/update.sh u1 zerog "what's new"`.
