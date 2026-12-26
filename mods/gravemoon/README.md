# Grave Moon (still a test)

A graveyard on a dead planet. **This is the first test version**: grey walls, to find out whether
the zombies are fun.

- Whoever dies gets up again 5 seconds later, as a zombie with their own face. Skeletons climb
  out of the graves too.
- They hunt whoever is nearest: one claw takes 15 health. For 3 seconds after you
  spawn they leave you alone.
- **Head**: dead for good. **Legs**: it crawls. **Body**: it falls, and gets up again.
- Rockets, grenades, plasma, lightning, the BFG and the gauntlet destroy it. Whoever dies like
  that doesn't get up either.
- Zombies give no points, and dying to one costs none.

## The four new guns

They stand in a pillar of light, so that you find them in the dark. The normal guns are there too.

| Gun | Key | What it does | Where |
|---|---|---|---|
| **Bone Staff** | G | Hit a corpse or a zombie and it fights for you for 30 seconds, with violet eyes. Its kills are yours. On empty ground a skeleton comes up, for 15 seconds. At most 4. Hitting somebody alive takes 35 health | violet light: in the middle of the tomb, and in the crypt below |
| **Toad Hex** | H | Turns a player into a toad for 4 seconds: tiny, jumps high, can't shoot. Walk over a toad to squash it. A zombie bursts. Fires fast; whoever was a toad can't become one again for 2 seconds | green light: left and right of the tomb, and in the crypt |
| **Fly Jar** | J | Breaks into a swarm that hunts whoever is nearest (not you) for 4 seconds, faster than you can run, round corners too, and eats them to the bone. Nobody who stands in water. Three jars' worth on one player carry them off through the air | yellow light: in front of and behind the tomb, and in the crypt |
| **Strangleroot** | K | Shoots a seed. Thorny roots come out of the ground where it lands and hold everybody there by the feet for 2.3 seconds: they can shoot, but not move. Jump about 5 times quickly to tear loose. Zombies are dragged back under | red light, only in the swamp: on the boardwalk to the tree, in the water behind the tree, and on the north bank |

The keys are in **Setup → Controls → Shoot**, if you want others.

## The swamp

Through the gate in the north wall of the graveyard. A giant dead tree with a platform in its
crown: the **quad damage** and a Fly Jar are up there. The big purple mushrooms throw you: two
in the water up into the tree, one on each side of the wall over it. A giant stone toad guards
a Toad Hex. A tunnel from the crypt comes up on the dry side. The water is shallow.

To play: `./play.sh gravemoon +map grave_moon`

For trying things out, in the console (key `~`): `gm_zombies` how many skeletons (6, 0 = no
zombies at all, at most 16), `gm_zombiespeed` (150, you run 320), `gm_zombiedamage` (15).
