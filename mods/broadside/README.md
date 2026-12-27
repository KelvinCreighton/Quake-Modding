# Broadside

Two pirate ships side by side at sunset, shooting each other to pieces while you fight on both of
them. The ships stand still: the sea, the islands and the sky go by.

To play: `./play.sh broadside +map broadside`

## The ships sink

- The two bars at the top are the two ships. **Cannonballs, kegs and rockets that hit a hull
  damage it.** The crew fires a gun now and then too, so it always goes on.
- The more damage, the deeper a ship lies and the higher the water stands inside: first the hold,
  then the gun deck. It burns and smokes more and more.
- At nothing left it goes down, and you have about 15 seconds to get off. Whoever did most of the
  damage gets 2 points. Soon a **new ship** with another name sails in from behind.

## The ship's guns

| | How |
|---|---|
| **Cannons** (four below deck, one on the main deck, one at the back of each ship) | Stand behind one, look where it should shoot, and press attack. 3.5 seconds or so to load |
| **Ropes** | Jump into one that hangs at the rail: it swings you to the other ship. Jump again to let go |
| **Nets** | Walk against them to climb: up from the sea, up the mast. Look down to climb down |
| **Mortar** at the front | Step into it and it throws you onto the other ship |
| **The brig**, deep below | The quad damage is in there. Whoever stands at the lever outside shuts the door for 7 seconds |
| **The sea** | It carries you back past the ships. After 5 seconds the sharks come |

## The three new guns

| Gun | Key | What it does | Where |
|---|---|---|---|
| **Blunderbuss** | G | A bucket of scrap: deadly close by. The pellets bounce off wood once. It kicks you back, so shoot at the floor to jump further | main deck |
| **Harpoon** | H | On a line. Hits a player: hold attack to reel them in. Hits wood: it pulls you there | on the front deck |
| **Powder Kegs** | J | Rolls along the deck and blows up after 2.4 seconds, or as soon as somebody shoots it. Floats. Very bad for ships | in the hold |

The keys are in **Setup → Controls → Shoot**, if you want others.

The normal guns: **railgun in the crow's nest** (climb the net behind the big mast), rocket launcher
and body armor in the captain's cabin, lightning gun up at the wheel, shotgun in the galley, grenade
launcher on the gun deck, plasma gun in the hold. The mega health is at the end of the plank.

For trying things out, in the console (key `~`): `g_shipCrew 0` = the crew doesn't shoot.
