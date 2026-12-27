# Broadside

Two pirate ships side by side at sunset, shooting each other to pieces while you fight on both of
them. The ships stand still: the sea, the islands and the sky go by. Each ship has two levels: the
open deck with its raised ends, and the gun deck below.

To play: `./play.sh broadside +map broadside`

## The ships sink

- The two bars at the top are the two ships. **Cannonballs, kegs and rockets that hit a hull
  damage it.** The crew fires a gun now and then too, so it always goes on.
- The more damage, the deeper a ship lies and the higher the water stands inside: first the gun
  deck, then the main deck. It burns and smokes more and more.
- At nothing left it goes down, and you have about 15 seconds to get off. Whoever did most of the
  damage gets 2 points. In a busy match a ship lasts about 1 to 2.5 minutes.

## Land ho!

- The ship that's left looks for land. About 45 seconds later it **ties up at an island** and stays for
  75 seconds, with its damage: it is **not** repaired. A clock at the top counts down.
- Two piers lead from the rail to the beach. The best things lie on land: mega health on the big hill, body armor in
  the hut, and nearly every gun.
- **"All aboard!"** comes 15 seconds before it sails. If you're still ashore then, run or jump: whoever
  stays on the island is left behind, and ghosts come for them.
- Out at sea a **new ship** with another name turns up ahead, and the fight goes on, until one
  sinks again.

## Getting around

| | How |
|---|---|
| **Ropes** | Stand close to one at the rail and press **jump** to grab it: it swings you to the other ship. Jump again lets go |
| **Cannons** (below deck, and on the upper decks) | Stand behind one, look where it should shoot, press attack. 3.5 seconds to load |
| **Cannon yourself** | At a cannon, press **jump** to climb in. The dots show where you'll fly. Attack fires you. Whoever you hit bursts; otherwise you land there. Jump climbs out again |
| **Nets** | Walk against them to climb: up from the sea, up the mast. Look down to climb down |
| **The brig**, at the back of the gun deck | Body armor is in there. Whoever stands at the lever outside shuts the door for 7 seconds |
| **The sea** | It carries you back past the ships. After 5 seconds the sharks come |
| **Barrels and boxes** | They break. About one in three has health or ammo in it. The red ones blow up. They're back after 40 seconds |

## The guns

| Gun | Key | What it does | Where |
|---|---|---|---|
| **Hook Hand** | 1 | You always have it. A hit steals the gun the other one holds (not the machinegun) | |
| **Machinegun** | 2 | As ever | |
| **Blunderbuss** | 3 | A bucket of scrap: deadly close by. The pellets bounce off wood once. It kicks you back | main deck, galley |
| **Hand Cannon** | 5 | Fast, heavy cannonballs that blow up. They fall: aim a bit higher at the other ship | captain's cabin |
| **Brass Musket** | 7 | One very strong shot, straight, that leaves a streak of smoke | crow's nest |
| **Treasure Map** | 8 | See below | |
| **Harpoon** | H | On a line. Hits a player: hold attack to reel them in. Hits wood: it pulls you there | front deck |
| **Powder Kegs** | J | Blows up on whatever it hits. Look down or crouch to put it there as a trap: it stays until it's shot. One keg sets off the next. **Hold the right mouse button and walk to pour a trail of powder**: a full keg is enough for about 2 seconds of running, and the bar above your ammo shows what is left in it. You can carry 10. For the powder: any shot or explosion lights it, it burns for 4 seconds, and it sets off the kegs that stand in it | gun deck, at the front |

The keys are in **Setup → Controls → Shoot**, if you want others.

## The treasure map

There is only one, and it's the only way to get the **quad damage**. The first one turns up after
about a minute, the next about a minute and a half after somebody used it. While you hold it you see
a red X and how far it is, often on the other ship. Hold it near the X and the quad damage (90 seconds) and a mega health come up
out of the floor. You can switch to another gun and fight whenever you like. If you die, you drop it.

## The kraken

When a fight has gone on for 1 to 1.5 minutes without a ship going down, something comes out of the sea
for the ship with the most players: the kraken or the undead crew, **by turns**. (If a ship sinks before
that, they stay away until the next fight.)

The kraken: the water round the ship goes dark and bubbles. Then tentacles come up, slam
onto the deck and grab people. **Cut off four within about 40 seconds** and it
leaves; those who did it get points. If not, a giant mouth pulls the whole ship under.

## The undead crew

Skeletons and drowned sailors climb up the sides of the ship and over the rail, and go for everybody on
board with cutlasses, below deck too. **They can be killed** with any gun, also while they climb. The line
at the top says how many are left. Some of them only chop holes in the ship, and all of them do when nobody
is on board: leave them alone and it goes down. Every third one you kill is a point, and whoever killed most
gets 2 more. After 80 seconds the sea takes the rest back.

(The ghosts on the island are others: nothing hurts those.)

For trying things out, in the console (key `~`): `g_shipCrew 0` = the crew doesn't shoot,
`g_krakenWait 0` = no kraken and no undead (or the seconds of fighting before it comes, about: 75),
`g_ashore 75` = how many seconds a ship stays at the island (20 or more).
