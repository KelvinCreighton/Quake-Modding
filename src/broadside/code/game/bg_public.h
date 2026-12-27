/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
//
// bg_public.h -- definitions shared by both the server game and client game modules

// because games can change separately from the main system version, we need a
// second version that must match between game and cgame

#define	GAME_VERSION		BASEGAME "-1"

#define	DEFAULT_GRAVITY		800
#define	GIB_HEALTH			-40
#define	ARMOR_PROTECTION	0.66

#define	MAX_ITEMS			256

#define	RANK_TIED_FLAG		0x4000

#define DEFAULT_SHOTGUN_SPREAD	700
#define DEFAULT_SHOTGUN_COUNT	11

#define	ITEM_RADIUS			15		// item sizes are needed for client side pickup detection

#define	LIGHTNING_RANGE		768

#define	SCORE_NOT_PRESENT	-9999	// for the CS_SCORES[12] when only one player is present

#define	VOTE_TIME			30000	// 30 seconds before vote times out

#define	MINS_Z				-24
#define	DEFAULT_VIEWHEIGHT	26
#define CROUCH_VIEWHEIGHT	12
#define	DEAD_VIEWHEIGHT		-16

//
// config strings are a general means of communicating variable length strings
// from the server to all connected clients.
//

// CS_SERVERINFO and CS_SYSTEMINFO are defined in q_shared.h
#define	CS_MUSIC				2
#define	CS_MESSAGE				3		// from the map worldspawn's message field
#define	CS_MOTD					4		// g_motd string for server message of the day
#define	CS_WARMUP				5		// server time when the match will be restarted
#define	CS_SCORES1				6
#define	CS_SCORES2				7
#define CS_VOTE_TIME			8
#define CS_VOTE_STRING			9
#define	CS_VOTE_YES				10
#define	CS_VOTE_NO				11

#define CS_TEAMVOTE_TIME		12
#define CS_TEAMVOTE_STRING		14
#define	CS_TEAMVOTE_YES			16
#define	CS_TEAMVOTE_NO			18

#define	CS_GAME_VERSION			20
#define	CS_LEVEL_START_TIME		21		// so the timer only shows the current level
#define	CS_INTERMISSION			22		// when 1, fraglimit/timelimit has been hit and intermission will start in a second or two
#define CS_FLAGSTATUS			23		// string indicating flag status in CTF
#define CS_SHADERSTATE			24
#define CS_BOTINFO				25

#define	CS_ITEMS				27		// string of 0's and 1's that tell which items are present

#define	CS_MODELS				32
#define	CS_SOUNDS				(CS_MODELS+MAX_MODELS)
#define	CS_PLAYERS				(CS_SOUNDS+MAX_SOUNDS)
#define CS_LOCATIONS			(CS_PLAYERS+MAX_CLIENTS)
#define CS_PARTICLES			(CS_LOCATIONS+MAX_LOCATIONS) 

#define CS_MAX					(CS_PARTICLES+MAX_LOCATIONS)

#if (CS_MAX) > MAX_CONFIGSTRINGS
#error overflow: (CS_MAX) > MAX_CONFIGSTRINGS
#endif

typedef enum {
	GT_FFA,				// free for all
	GT_TOURNAMENT,		// one on one tournament
	GT_SINGLE_PLAYER,	// single player ffa

	//-- team games go after this --

	GT_TEAM,			// team deathmatch
	GT_CTF,				// capture the flag
	GT_1FCTF,
	GT_OBELISK,
	GT_HARVESTER,
	GT_MAX_GAME_TYPE
} gametype_t;

typedef enum { GENDER_MALE, GENDER_FEMALE, GENDER_NEUTER } gender_t;

/*
===================================================================================

PMOVE MODULE

The pmove code takes a player_state_t and a usercmd_t and generates a new player_state_t
and some other output data.  Used for local prediction on the client game and true
movement on the server game.
===================================================================================
*/

typedef enum {
	PM_NORMAL,		// can accelerate and turn
	PM_NOCLIP,		// noclip movement
	PM_SPECTATOR,	// still run into walls
	PM_DEAD,		// no acceleration or turning, but free falling
	PM_FREEZE,		// stuck in place with no control
	PM_INTERMISSION,	// no movement or status bar
	PM_SPINTERMISSION	// no movement or status bar
} pmtype_t;

typedef enum {
	WEAPON_READY, 
	WEAPON_RAISING,
	WEAPON_DROPPING,
	WEAPON_FIRING
} weaponstate_t;

// pmove->pm_flags
#define	PMF_DUCKED			1
#define	PMF_JUMP_HELD		2
#define	PMF_BACKWARDS_JUMP	8		// go into backwards land
#define	PMF_BACKWARDS_RUN	16		// coast down to backwards run
#define	PMF_TIME_LAND		32		// pm_time is time before rejump
#define	PMF_TIME_KNOCKBACK	64		// pm_time is an air-accelerate only time
#define	PMF_TIME_WATERJUMP	256		// pm_time is waterjump
#define	PMF_RESPAWNED		512		// clear after attack and jump buttons come up
#define	PMF_USE_ITEM_HELD	1024
#define PMF_GRAPPLE_PULL	2048	// pull towards grapple location
#define PMF_FOLLOW			4096	// spectate following another player
#define PMF_SCOREBOARD		8192	// spectate as a scoreboard
#define PMF_INVULEXPAND		16384	// invulnerability sphere set to full size

#define	PMF_ALL_TIMES	(PMF_TIME_WATERJUMP|PMF_TIME_LAND|PMF_TIME_KNOCKBACK)

#define	MAXTOUCH	32
typedef struct {
	// state (in / out)
	playerState_t	*ps;

	// command (in)
	usercmd_t	cmd;
	int			tracemask;			// collide against these types of surfaces
	int			debugLevel;			// if set, diagnostic output will be printed
	qboolean	noFootsteps;		// if the game is setup for no footsteps by the server
	qboolean	gauntletHit;		// true if a gauntlet attack would actually hit something

	int			framecount;

	// results (out)
	int			numtouch;
	int			touchents[MAXTOUCH];

	vec3_t		mins, maxs;			// bounding box size

	int			watertype;
	int			waterlevel;

	float		xyspeed;

	// for fixed msec Pmove
	int			pmove_fixed;
	int			pmove_msec;

	// callbacks to test the world
	// these will be different functions during game and cgame
	void		(*trace)( trace_t *results, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, int passEntityNum, int contentMask );
	int			(*pointcontents)( const vec3_t point, int passEntityNum );
} pmove_t;

// broadside: the ships (bg_ships.c, g_ships.c). The heights are those of maps/broadside.py
#define SHIP_GAP			500		// the middle of each ship from x = 0
#define SHIP_KEEL			-228
#define SHIP_GUN			36
#define SHIP_MAIN			252
#define SHIP_QUARTER		456
#define SHIP_FORE			396
#define SHIP_NEST			972
#define SHIP_STERN			-1050	// y of its two ends
#define SHIP_BOW			1155
#define SHIP_SIDE			270		// half the width inside, in the middle
#define SHIP_WALL			30

#define SHIP_AFLOAT			0
#define SHIP_GOING			1		// too much: down it goes
#define SHIP_LOST			2		// under water. You fall right through it
#define SHIP_COMING			3		// the next one

typedef struct {
	vec3_t	org;		// how far from where it belongs
	float	flood;		// height of the water inside, in the world
	int		state;
} bgShip_t;

extern	bgShip_t	bg_ships[3];	// the third is the island (g_ships.c): SHIP_COMING, SHIP_AFLOAT = it lies there, SHIP_GOING = the ship leaves soon
extern	float		bg_sailing;		// how fast the ships go, 1 = as usual, 0 = at anchor

// the island
#define ISLE_Y				-5200	// where it is in the map (maps/broadside.py)
#define LANDS				4		// kinds of places where a ship puts in: 0 = the island, 1 = Skull Grotto, 2 = Wreckers' Shore, 3 = The Hag's Mire
#define LAND_CAVE			1
#define LAND_SHORE			2
#define LAND_MIRE			3
#define LAND_APART			10600	// so far in front of the one before each of them is made
extern	int		bg_land;			// the one that is there now (or was last)
#define ISLE_X				1042	// how far from x = 0 when it's there: its piers end at the rail of the ship
#define ISLE_WIDE			1240
#define ISLE_LONG			1960
#define ISLE_NONE			0		// s.weapon of it
#define ISLE_NEAR			1
#define ISLE_HERE			2		// s.time2 = when the ship sails
#define ISLE_LEFT			3
#define SAIL_SPEED			160.0f

// Wreckers' Shore (g_shore.c, maps/lands/shore.py). All of it goes by how long it is until the ship sails
extern	int		bg_stormEnd;		// then. 0 = we aren't there
#define WAVE_EVERY			20000	// ms
#define WAVE_RUNS			6600	// so long one is on its way
#define WAVE_FROM			2300	// y in the numbers of the place. It comes from ahead
#define WAVE_SPEED			690
#define WAVE_HIGH			112.0f	// over the sea
#define WAVE_WIDE			1130
#define WAVE_PUSH			560
#define BOLT_EVERY			17000
#define BOLT_CRACKLES		2600	// ms before one strikes
#define BOLT_WIDE			165
#define BOLT_DAMAGE			120
#define SHORE_TOWER			{ 0, 1450, 671 }		// where you stand up there, and the points above
#define SHORE_BOW			{ 0, -1240, 489 }
#define SHORE_TOWER_TIP		{ 0, 1450, 941 }
#define SHORE_BOW_TIP		{ 0, -1130, 927 }
#define SHORE_LAMP			733
qboolean BG_WaveAt( int time, float *y );
float BG_WaveHigh( float behind );

// The Hag's Mire (g_mire.c, maps/lands/mire.py)
extern	int		bg_sails;			// when the ship sails, from any of the places. 0 = we aren't there
#define HUT_SITS			0		// what the hut does (and generic1 of EV_HUT)
#define HUT_RISES			1
#define HUT_WALKS			2
#define HUT_SINKS			3
#define HUT_SITES			{ { 0, 135 }, { -70, 850 }, { 70, -660 } }		// (SITES in mire.py)
#define HUT_EVERY			25000	// ms
#define HUT_LIFT			135		// so high it goes
#define HUT_RISE_TIME		1500
#define HUT_SINK_TIME		900
#define HUT_SPEED			290
int BG_HutAt( int time, vec3_t from, vec3_t to, int *start, int *msec );
#define HANDS_HOLD			1100	// ms
#define MIRE_SLOW			0.68f	// so fast you are in its water

qboolean BG_OnIsle( const vec3_t p );
void BG_Tentacle( const entityState_t *es, const vec3_t org, const vec3_t held, int time, vec3_t *at );

float BG_ShipWidth( float y );
void BG_ToShip( int ship, const vec3_t p, vec3_t out );
void BG_FromShip( int ship, const vec3_t p, vec3_t out );
int BG_ShipAt( const vec3_t p, float more );
int BG_ShipContents( const vec3_t p, int contents );

// what a func_ship is (s.generic1 of it, + 16 for the second ship)
#define PART_HULL			1		// s.weapon = state, s.frame = how whole it still is (%), s.otherEntityNum2 = its name
#define PART_FLOOD			2
#define PART_GATE			4
#define PART_LEVER			5
#define PART_SEA			7		// what you see of the sea. s.apos = how far the ships have come (along y)
#define PART_ISLE			8
#define PART_WRECK			3		// a piece of the wreck on the shore
#define PART_HUT			9		// the one that walks
#define PART_BIT			6		// a piece that can break off. Nobody is told about them one by one: the hull has them all.
#define MAX_BITS			80		// Its s.time, s.time2, s.powerups = which ones are gone, s.otherEntityNum = model of the first, s.legsAnim = how many
#define BIT_GONE( es, i )	( ( ( i ) < 32 ? ( es )->time >> ( i ) : ( i ) < 64 ? ( es )->time2 >> ( ( i ) - 32 ) : ( es )->powerups >> ( ( i ) - 64 ) ) & 1 )

#define TR_COURSE			7		// along y, trDelta[1] a second at first, trDelta[0] a second after trDuration
#define TR_SAIL				6		// a trajectory: comes from trBase + trDelta, slower and slower, and stops at trBase

// the guns of the ships
#define SHIPGUN_YAW			19		// how far it turns to each side
#define SHIPGUN_UP			14
#define SHIPGUN_DOWN		9
#define SHIPGUN_BACK		52		// you stand so far behind its middle
#define SHIPGUN_AXLE		26		// height over the deck
#define SHIPGUN_RELOAD		3500
#define SHIPGUN_FUSE		1100	// the crew lights it so long before it goes off
#define BALL_SPEED			2600
#define BALL_GRAVITY		320
#define MISSILE_BALL		77		// s.generic1 of such an ET_MISSILE

// the ropes
#define ROPE_LENGTH			462
#define ROPE_HOME_X			250		// where the free end waits, in the numbers of its ship
#define ROPE_HOME_Z			( SHIP_MAIN + 60 )
#define ROPE_GRAB			76
#define ROPE_BACK			2600	// ms until it's home again after somebody let go
#define SWING_START			345		// what you jump off with
#define SWING_LIFT			64		// the rope gets so much shorter ...
#define SWING_LIFT_AT		170		// ... this far from the middle: over the rails
#define SWING_HIGH			260		// and so much more at most, when the other ship lies higher
#define ROPE_TOP			690		// the upper end, in the numbers of its ship (ANCHOR in broadside.py)
#define SWING_SPEED			640
#define SWING_ACCEL			70
#define SWING_TUG			400
#define CLIMB_SPEED			280

// things that break (g_deck.c)
#define BREAK_BARREL		0
#define BREAK_CRATE			1
#define BREAK_RED			2		// powder
#define SPIKE_HANGS			260		// ms from the shot until it falls
#define SPIKE_GRAVITY		1700.0f
#define BREAK_SPIKE			3		// a stone icicle in the cave. origin2[2] = so far it falls, time2 = since then

// the kraken (g_kraken.c). ET_TENTACLE: origin = where it comes out of the sea, angles2[0] = its height over the
// main deck, generic1 = ship + 2 * number, frame = TENT_*, time = since when, origin2 = what it reaches for, time2 = health %
#define KRAKEN_COMES		0		// generic1 of EV_KRAKEN
#define KRAKEN_GRIPS		1
#define KRAKEN_LEAVES		2
#define KRAKEN_EATS			3
#define KRAKEN_SNAPS		4
#define KRAKEN_WARNS		6000	// ms
#define JAWS_DEPTH			340		// so deep a ship is when they shut (ET_MOUTH: s.time2 = when they start to)
#define JAWS_SHUT			300		// ms, so long that takes
#define KRAKEN_TENTACLES	6
#define TENT_PIECES			17
#define TENT_RISES			0
#define TENT_SWAYS			1
#define TENT_AIMS			2		// raised over origin2
#define TENT_HITS			3
#define TENT_HOLDS			4		// otherEntityNum = somebody, at origin2
#define TENT_LEAVES			5
#define TENT_AIM_TIME		850

// the undead crew (g_boarders.c). ET_BOARDER: frame = BOARD_* since time, generic1 = looks like a ghost of that number
#define BOARD_CLIMBS		0
#define BOARD_WALKS			1
#define BOARD_SWINGS		2
#define BOARD_CHOPS			3		// at the ship
#define BOARD_FALLS			4		// dead (from here on)
#define BOARD_GONE			5		// in pieces
#define BOARD_LIES			3200	// ms
#define BOARD_COMES			0		// generic1 of EV_BOARD. otherEntityNum = which one, otherEntityNum2 = ship, eventParm = so many to go
#define BOARD_RISES			1
#define BOARD_SLASH			2
#define BOARD_CHOP			3
#define BOARD_HURT			4
#define BOARD_KILLED		5
#define BOARD_BURST			6
#define BOARD_OVER			7

#define CROW_CAWS			0		// generic1 of EV_CROW (g_crows.c)
#define CROW_PECKS			1
#define CROW_DIES			2

// the drowned dead (g_ghosts.c). ET_GHOST: origin2 = where on the island, frame = GHOST_* since time
#define GHOST_LOOKS			4		// generic1
#define GHOST_RISES			0
#define GHOST_WALKS			1
#define GHOST_SWINGS		2
#define GHOST_FADES			3
#define GHOST_RISE_TIME		1100
#define GHOST_FADE_TIME		1800

// what has got you (STAT_HELD)
#define HELD_CANNON			1		// you sit in a gun of the ship, and are the ball
#define HELD_TENTACLE		2
#define HELD_TRIGGER		4		// you fired a gun of the ship: your own not until you let the button go
#define HELD_NAILED			8		// a plank went through your coat
#define HELD_MIRROR			16		// (nothing has got you:) the gun you have in the place of WP_DOLL is the mirror
#define HELD_HANDS			32		// somebody in the swamp has your feet
#define HELD_FAST			( HELD_CANNON | HELD_TENTACLE | HELD_NAILED | HELD_HANDS )	// you can't walk away
#define FLY_SPEED			1150	// out of the gun
#define FLY_UP				62		// so steep at most
#define FLY_LIFT			13		// higher than you look, so that what you look at is about where you land
#define FLY_FROM			140		// this far in front of the gun you start


// broadside: the guns (g_pirateguns.c)
#define TRIDENT_FIRE_TIME	500
#define TRIDENT_AMMO		15
#define TRIDENT_DAMAGE		80		// (GUN_STRENGTH of it reaches a player: 60)
#define TRIDENT_JUMP_DAMAGE	70
#define TRIDENT_RANGE		1700
#define TRIDENT_JUMPS		3		// from one to the next
#define TRIDENT_JUMP		420		// so far. In the water twice that
#define CONCH_FIRE_TIME		650
#define CONCH_AMMO			15
#define CONCH_SPEED			1350
#define CONCH_DAMAGE		60		// and with each echo it's stronger:
#define CONCH_LOUDER		25
#define CONCH_MOST			160
#define CONCH_ECHOES		6
#define CONCH_WIDE			44		// so far from its middle it gets you
#define CONCH_LEANS			900		// so far away it finds you after a wall
#define CONCH_LASTS			2600	// ms
#define JONES_DAMAGE		80		// Davy Jones' Cannon, its blast as well (60 for a player)
#define GEODE_FIRE_TIME		850
#define GEODE_AMMO			12
#define GEODE_SPEED			1250
#define GEODE_GRAVITY		500
#define GEODE_HIT			66		// the stone in your face (50 for a player)
#define GEODE_SPIKES		100		// what grows out of it
#define GEODE_REACH			125
#define GEODE_STAYS			7000	// ms, if nobody shoots it
#define GEODE_BURST			95		// when it breaks
#define GEODE_BURST_FAR		230
#define PLANK_FIRE_TIME		600
#define PLANK_AMMO			15
#define PLANK_SPEED			1900
#define PLANK_GRAVITY		260
#define PLANK_DAMAGE		80		// (60 for a player)
#define PLANK_HALF			46		// half so long
#define PLANK_HEALTH		45
#define PLANK_STAYS			25000	// ms
#define PLANK_NAILS			1000	// so long it holds somebody ...
#define PLANK_NAILS_FAR		150		// ... at a wall so far behind them
#define PLANK_STICKS		0		// generic1 of EV_PLANK
#define PLANK_BREAKS		1
#define PLANK_NAILS_IT		2
#define PLANK_PIN			3		// (no plank: a pin of the doll)
#define WHIP_FIRE_TIME		700
#define WHIP_AMMO			20
#define WHIP_REACH			260
#define WHIP_WIDE			0.34f	// cosine, to each side
#define WHIP_SWINGS			340		// ms
#define WHIP_DAMAGE			80		// (60 for a player)
#define WHIP_FLUNG			93		// what it throws (70)
#define WHIP_SPEED			1350
#define WHIP_GRAVITY		500
#define DOLL_AMMO			15		// the voodoo doll: pins
#define DOLL_FIRE_TIME		650
#define DOLL_STAB_TIME		480
#define DOLL_PIN_SPEED		2300
#define DOLL_PIN_DAMAGE		11
#define DOLL_LASTS			6500	// ms
#define DOLL_STABS			3
#define DOLL_STAB_DAMAGE	27		// (20 for a player)
#define DOLL_THROWN_DAMAGE	45
#define DOLL_MOST			95		// then there's nothing left of it. (All together about 80 for a player)
#define DOLL_TWISTS			24		// health: its head comes off
#define DOLL_FREES			40		// so much you do to whoever has you, and you're free
#define DOLL_SHAKES			520		// degrees per second
#define DOLL_SWING			600
#define DOLL_THROW			1080
#define DOLL_SLAMS			250		// speed they lose at once, when they hit something
#define DOLL_LANDS			150		// (the same, when they're thrown)
#define DOLL_BOUND			0		// generic1 of EV_DOLL. otherEntityNum = who has it, otherEntityNum2 = whose it is
#define DOLL_STAB			1
#define DOLL_SWUNG			2
#define DOLL_SLAM			3
#define DOLL_THROWN			4
#define DOLL_TWIST			5
#define DOLL_ENDS			6
#define MIRROR_AMMO			10		// the mirror shard
#define MIRROR_FIRE_TIME	620		// (the copy's)
#define MIRROR_USE_TIME		1000	// (yours)
#define MIRROR_LASTS		12000	// ms
#define MIRROR_EACH			2		// so many copies of you at once
#define MIRROR_SPEED		245
#define MIRROR_HEALTH		55
#define MIRROR_DAMAGE		80		// what it does to whoever breaks it (60)
#define MIRROR_SHOT_DAMAGE	8		// (6)
#define MIRROR_COMES		0		// generic1 of EV_MIRROR
#define MIRROR_BREAKS		1
#define MIRROR_CUTS			2		// otherEntityNum: it comes back to them
#define MIRROR_ENDS			3
#define WHIP_PLANK			3		// after BREAK_RED: ps.generic1 = what the whip holds, + 1
#define HOOK_FIRE_TIME		500
#define HOOK_REACH			104
#define HOOK_WIDE			15		// so far next to somebody still gets them
#define MAP_REACH			100		// so close to the X, with the map in your hands
#define POWDER_BURNS		4000	// ms, one heap of it
#define BLUNDER_AMMO		8
#define BLUNDER_FIRE_TIME	1100
#define BLUNDER_PELLETS		14
#define BLUNDER_DAMAGE		6		// every other pellet one less: 5 and 4 for a player, 63 if all of them hit
#define BLUNDER_SPREAD		1100
#define BLUNDER_RANGE		1400
#define BLUNDER_KICK		330		// it throws you back
#define HARPOON_AMMO		8
#define HARPOON_FIRE_TIME	450
#define HARPOON_SPEED		4600
#define HARPOON_RANGE		2300
#define HARPOON_DAMAGE		45
#define HARPOON_PULL		760
#define HARPOON_PULL_TIME	3200	// (enough for the whole range)
#define CANNON_AMMO			30		// the hand cannon
#define CANNON_FIRE_TIME	355
#define CANNON_SPEED		1500
#define CANNON_GRAVITY		600		// its balls fall: aim higher at the other ship
#define CANNON_DAMAGE		53		// (40 for a player)
#define CANNON_BLAST		33		// near it (25)
#define CANNON_RADIUS		240
#define KEG_AMMO			10		// (a box of them has 5)
#define KEG_MAX				20		// more nobody can carry
#define KEG_HEAPS			15		// so many heaps of powder are in one (40 or more apart)
#define GUN_STRENGTH		0.75f	// all guns together: so much of their damage reaches a player (g_combat.c)
#define BIG_GUNS			( ( 1 << WP_BFG ) | ( 1 << WP_TRIDENT ) | ( 1 << WP_CONCH ) | ( 1 << WP_GEODE ) | ( 1 << WP_PLANK ) | ( 1 << WP_WHIP ) | ( 1 << WP_DOLL ) | ( 1 << WP_MIRROR ) )	// nobody carries two of these
#define BIG_GUN_LEFT		5		// so many shots at least are in one that a dead player drops
#define AMMO_POURED			WP_NONE	// ps.ammo of a gun there isn't: heaps that are gone from the keg in your hands
#define KEG_FIRE_TIME		600
#define BUTTON_POUR			BUTTON_AFFIRMATIVE	// with kegs, or somebody's doll, in your hands: right mouse button (cg_deck.c)
#define KEG_SPEED			620
#define KEG_FUSE			2400
#define KEG_STANDS			90000
#define KEG_DAMAGE			40		// (30 for a player)
#define KEG_RADIUS			200

// if a full pmove isn't done on the client, you can just update the angles
void PM_UpdateViewAngles( playerState_t *ps, const usercmd_t *cmd );
void Pmove (pmove_t *pmove);

//===================================================================================


// player_state->stats[] indexes
// NOTE: may not have more than 16
typedef enum {
	STAT_HEALTH,
	STAT_HOLDABLE_ITEM,
#ifdef MISSIONPACK
	STAT_PERSISTANT_POWERUP,
#endif
	STAT_WEAPONS,					// 16 bit fields
	STAT_ARMOR,				
	STAT_DEAD_YAW,					// look this direction when dead (FIXME: get rid of?)
	STAT_CLIENTS_READY,				// bit mask of clients wishing to exit the intermission (FIXME: configstring?)
	STAT_MAX_HEALTH,					// health / armor limit, changeable by handicap
	STAT_ROPE,						// broadside: you hang on a rope, this long
	STAT_SHIPGUN,					// broadside: the ship's gun you stand at, entity number + 1
	STAT_LINE,						// broadside: your harpoon is out: 1 = flying, 2 = stuck, 3 = in somebody
	STAT_HELD						// broadside: HELD_*
} statIndex_t;


// player_state->persistant[] indexes
// these fields are the only part of player_state that isn't
// cleared on respawn
// NOTE: may not have more than 16
typedef enum {
	PERS_SCORE,						// !!! MUST NOT CHANGE, SERVER AND GAME BOTH REFERENCE !!!
	PERS_HITS,						// total points damage inflicted so damage beeps can sound on change
	PERS_RANK,						// player rank or team rank
	PERS_TEAM,						// player team
	PERS_SPAWN_COUNT,				// incremented every respawn
	PERS_PLAYEREVENTS,				// 16 bits that can be flipped for events
	PERS_ATTACKER,					// clientnum of last damage inflicter
	PERS_ATTACKEE_ARMOR,			// health/armor of last person we attacked
	PERS_KILLED,					// count of the number of times you died
	// player awards tracking
	PERS_IMPRESSIVE_COUNT,			// two railgun hits in a row
	PERS_EXCELLENT_COUNT,			// two successive kills in a short amount of time
	PERS_DEFEND_COUNT,				// defend awards
	PERS_ASSIST_COUNT,				// assist awards
	PERS_GAUNTLET_FRAG_COUNT,		// kills with the guantlet
	PERS_CAPTURES					// captures
} persEnum_t;


// entityState_t->eFlags
#define	EF_DEAD				0x00000001		// don't draw a foe marker over players with EF_DEAD
#ifdef MISSIONPACK
#define EF_TICKING			0x00000002		// used to make players play the prox mine ticking sound
#endif
#define	EF_TELEPORT_BIT		0x00000004		// toggled every time the origin abruptly changes
#define	EF_AWARD_EXCELLENT	0x00000008		// draw an excellent sprite
#define EF_PLAYER_EVENT		0x00000010
#define	EF_BOUNCE			0x00000010		// for missiles
#define	EF_BOUNCE_HALF		0x00000020		// for missiles
#define	EF_AWARD_GAUNTLET	0x00000040		// draw a gauntlet sprite
#define	EF_NODRAW			0x00000080		// may have an event, but no model (unspawned items)
#define	EF_FIRING			0x00000100		// for lightning gun
#define	EF_KAMIKAZE			0x00000200
#define	EF_MOVER_STOP		0x00000400		// will push otherwise
#define EF_AWARD_CAP		0x00000800		// draw the capture sprite
#define	EF_TALK				0x00001000		// draw a talk balloon
#define	EF_CONNECTION		0x00002000		// draw a connection trouble sprite
#define	EF_VOTED			0x00004000		// already cast a vote
#define	EF_AWARD_IMPRESSIVE	0x00008000		// draw an impressive sprite
#define	EF_AWARD_DEFEND		0x00010000		// draw a defend sprite
#define	EF_AWARD_ASSIST		0x00020000		// draw a assist sprite
#define EF_AWARD_DENIED		0x00040000		// denied
#define EF_TEAMVOTED		0x00080000		// already cast a team vote

// NOTE: may not have more than 16
typedef enum {
	PW_NONE,

	PW_QUAD,
	PW_BATTLESUIT,
	PW_HASTE,
	PW_INVIS,
	PW_REGEN,
	PW_FLIGHT,

	PW_REDFLAG,
	PW_BLUEFLAG,
	PW_NEUTRALFLAG,

	PW_SCOUT,
	PW_GUARD,
	PW_DOUBLER,
	PW_AMMOREGEN,
	PW_INVULNERABILITY,

	PW_NUM_POWERUPS

} powerup_t;

typedef enum {
	HI_NONE,

	HI_TELEPORTER,
	HI_MEDKIT,
	HI_KAMIKAZE,
	HI_PORTAL,
	HI_INVULNERABILITY,

	HI_NUM_HOLDABLE
} holdable_t;


typedef enum {
	WP_NONE,

	WP_GAUNTLET,
	WP_MACHINEGUN,
	WP_SHOTGUN,
	WP_GRENADE_LAUNCHER,
	WP_ROCKET_LAUNCHER,
	WP_LIGHTNING,
	WP_RAILGUN,
	WP_PLASMAGUN,
	WP_BFG,
	WP_GRAPPLING_HOOK,
#ifdef MISSIONPACK
	WP_NAILGUN,
	WP_PROX_LAUNCHER,
	WP_CHAINGUN,
#endif

	// broadside: these took the places (and keys) of guns that aren't here
	WP_BLUNDER = WP_SHOTGUN,
	WP_TRIDENT = WP_LIGHTNING,		// Neptune's: the other big gun of the island
	WP_MAP = WP_PLASMAGUN,			// the treasure map: you hold it to read it
	WP_PLANK = WP_GRAPPLING_HOOK,	// the plank gun and the kraken whip: the big guns of the shore
	WP_DOLL = WP_GRENADE_LAUNCHER,	// the voodoo doll, or the mirror shard (HELD_MIRROR): the big guns of the mire
	WP_CONCH = 11,					// the siren's conch and the geode gun: the big guns of the cave
	WP_HARPOON = 12,
	WP_KEG,				// powder kegs
	WP_GEODE,
	WP_WHIP,						// (15: there can't be any more)

	WP_NUM_WEAPONS
} weapon_t;

// The mirror shard shares its place among the guns with the doll: there's no more room. It's a gun of its own as an item,
// as an entity's "weapon", and for everything you see of it
#define WP_MIRROR			16
#define GUN_LOOKS			17
#define BG_HasDoll( ps )	( (ps)->weapon == WP_DOLL && (ps)->generic1 && !( (ps)->stats[STAT_HELD] & HELD_MIRROR ) )	// of player generic1 - 1
#define ONE_OF_THESE		( BIG_GUNS | ( 1 << WP_MAP ) )	// you can carry only one: a big gun, or a treasure map
#define BG_GunLook( ps )	( (ps)->weapon == WP_DOLL && ( (ps)->stats[STAT_HELD] & HELD_MIRROR ) ? WP_MIRROR : (ps)->weapon )


// reward sounds (stored in ps->persistant[PERS_PLAYEREVENTS])
#define	PLAYEREVENT_DENIEDREWARD		0x0001
#define	PLAYEREVENT_GAUNTLETREWARD		0x0002
#define PLAYEREVENT_HOLYSHIT			0x0004

// entityState_t->event values
// entity events are for effects that take place relative
// to an existing entities origin.  Very network efficient.

// two bits at the top of the entityState->event field
// will be incremented with each change in the event so
// that an identical event started twice in a row can
// be distinguished.  And off the value with ~EV_EVENT_BITS
// to retrieve the actual event number
#define	EV_EVENT_BIT1		0x00000100
#define	EV_EVENT_BIT2		0x00000200
#define	EV_EVENT_BITS		(EV_EVENT_BIT1|EV_EVENT_BIT2)

#define	EVENT_VALID_MSEC	300

typedef enum {
	EV_NONE,

	EV_FOOTSTEP,
	EV_FOOTSTEP_METAL,
	EV_FOOTSPLASH,
	EV_FOOTWADE,
	EV_SWIM,

	EV_STEP_4,
	EV_STEP_8,
	EV_STEP_12,
	EV_STEP_16,

	EV_FALL_SHORT,
	EV_FALL_MEDIUM,
	EV_FALL_FAR,

	EV_JUMP_PAD,			// boing sound at origin, jump sound on player

	EV_JUMP,
	EV_WATER_TOUCH,	// foot touches
	EV_WATER_LEAVE,	// foot leaves
	EV_WATER_UNDER,	// head touches
	EV_WATER_CLEAR,	// head leaves

	EV_ITEM_PICKUP,			// normal item pickups are predictable
	EV_GLOBAL_ITEM_PICKUP,	// powerup / team sounds are broadcast to everyone

	EV_NOAMMO,
	EV_CHANGE_WEAPON,
	EV_FIRE_WEAPON,

	EV_USE_ITEM0,
	EV_USE_ITEM1,
	EV_USE_ITEM2,
	EV_USE_ITEM3,
	EV_USE_ITEM4,
	EV_USE_ITEM5,
	EV_USE_ITEM6,
	EV_USE_ITEM7,
	EV_USE_ITEM8,
	EV_USE_ITEM9,
	EV_USE_ITEM10,
	EV_USE_ITEM11,
	EV_USE_ITEM12,
	EV_USE_ITEM13,
	EV_USE_ITEM14,
	EV_USE_ITEM15,

	EV_ITEM_RESPAWN,
	EV_ITEM_POP,
	EV_PLAYER_TELEPORT_IN,
	EV_PLAYER_TELEPORT_OUT,

	EV_GRENADE_BOUNCE,		// eventParm will be the soundindex

	EV_GENERAL_SOUND,
	EV_GLOBAL_SOUND,		// no attenuation
	EV_GLOBAL_TEAM_SOUND,

	EV_BULLET_HIT_FLESH,
	EV_BULLET_HIT_WALL,

	EV_MISSILE_HIT,
	EV_MISSILE_MISS,
	EV_MISSILE_MISS_METAL,
	EV_RAILTRAIL,
	EV_SHOTGUN,
	EV_BULLET,				// otherEntity is the shooter

	EV_PAIN,
	EV_DEATH1,
	EV_DEATH2,
	EV_DEATH3,
	EV_OBITUARY,

	EV_POWERUP_QUAD,
	EV_POWERUP_BATTLESUIT,
	EV_POWERUP_REGEN,

	EV_GIB_PLAYER,			// gib a previously living player
	EV_SCOREPLUM,			// score plum

//#ifdef MISSIONPACK
	EV_PROXIMITY_MINE_STICK,
	EV_PROXIMITY_MINE_TRIGGER,
	EV_KAMIKAZE,			// kamikaze explodes
	EV_OBELISKEXPLODE,		// obelisk explodes
	EV_OBELISKPAIN,			// obelisk is in pain
	EV_INVUL_IMPACT,		// invulnerability sphere impact
	EV_JUICED,				// invulnerability juiced effect
	EV_LIGHTNINGBOLT,		// lightning bolt bounced of invulnerability sphere
//#endif

	EV_DEBUG_LINE,
	EV_STOPLOOPINGSOUND,
	EV_TAUNT,
	EV_TAUNT_YES,
	EV_TAUNT_NO,
	EV_TAUNT_FOLLOWME,
	EV_TAUNT_GETFLAG,
	EV_TAUNT_GUARDBASE,
	EV_TAUNT_PATROL,

	EV_BLUNDER,				// broadside: origin2 = direction, eventParm = seed, otherEntityNum = who
	EV_SHIPGUN_FIRE,		// eventParm = ByteToDir
	EV_BALL_HIT,			// eventParm = direction, generic1: 0 = wood, 1 = somebody, 2 = the sea
	EV_HARPOON_HIT,			// generic1: 1 = in somebody
	EV_KEG_BOUNCE,
	EV_KEG_BLAST,
	EV_BITE,
	EV_SHIP_DOWN,			// generic1 = ship
	EV_SHIP_NEW,
	EV_STOLEN,				// a hook took a gun. eventParm = weapon, otherEntityNum = who has it now, otherEntityNum2 = who had it
	EV_BREAK,				// generic1 = kind of ET_BREAKABLE
	EV_TREASURE,
	EV_KRAKEN,				// generic1 = KRAKEN_*
	EV_TENTACLE,			// generic1: 0 = comes up, 1 = hits the deck, 2 = grabs, 3 = is cut off
	EV_GHOST,				// generic1: 0 = comes up, 1 = swings, 2 = goes back
	EV_BOARD,				// generic1 = BOARD_COMES ...
	EV_BOLT,				// lightning of the trident: from here to origin2. generic1: 0 = into something, 1 = into somebody, 2 = it jumped there
	EV_CROW,				// generic1 = CROW_CAWS ...
	EV_FLYING,				// somebody was fired out of a cannon
	EV_ECHO,				// the sound of the conch comes back from a wall. generic1 = how often it has
	EV_CRYSTAL,				// generic1: 0 = it grows, 1 = it breaks, 2 = a stone icicle comes loose
	EV_PLANK,				// generic1 = PLANK_*
	EV_WHIP,				// generic1: 0 = it hit somebody, else it took this (WHIP_PLANK), otherEntityNum = whose
	EV_WRECK,				// a piece breaks off the wreck: modelindex
	EV_HUT,					// generic1: HUT_RISES, HUT_SITS (it's down)
	EV_HANDS,				// out of the swamp. otherEntityNum = whose feet
	EV_DOLL,				// generic1 = DOLL_*
	EV_MIRROR,				// generic1 = MIRROR_*

} entity_event_t;


typedef enum {
	GTS_RED_CAPTURE,
	GTS_BLUE_CAPTURE,
	GTS_RED_RETURN,
	GTS_BLUE_RETURN,
	GTS_RED_TAKEN,
	GTS_BLUE_TAKEN,
	GTS_REDOBELISK_ATTACKED,
	GTS_BLUEOBELISK_ATTACKED,
	GTS_REDTEAM_SCORED,
	GTS_BLUETEAM_SCORED,
	GTS_REDTEAM_TOOK_LEAD,
	GTS_BLUETEAM_TOOK_LEAD,
	GTS_TEAMS_ARE_TIED,
	GTS_KAMIKAZE
} global_team_sound_t;

// animations
typedef enum {
	BOTH_DEATH1,
	BOTH_DEAD1,
	BOTH_DEATH2,
	BOTH_DEAD2,
	BOTH_DEATH3,
	BOTH_DEAD3,

	TORSO_GESTURE,

	TORSO_ATTACK,
	TORSO_ATTACK2,

	TORSO_DROP,
	TORSO_RAISE,

	TORSO_STAND,
	TORSO_STAND2,

	LEGS_WALKCR,
	LEGS_WALK,
	LEGS_RUN,
	LEGS_BACK,
	LEGS_SWIM,

	LEGS_JUMP,
	LEGS_LAND,

	LEGS_JUMPB,
	LEGS_LANDB,

	LEGS_IDLE,
	LEGS_IDLECR,

	LEGS_TURN,

	TORSO_GETFLAG,
	TORSO_GUARDBASE,
	TORSO_PATROL,
	TORSO_FOLLOWME,
	TORSO_AFFIRMATIVE,
	TORSO_NEGATIVE,

	MAX_ANIMATIONS,

	LEGS_BACKCR,
	LEGS_BACKWALK,
	FLAG_RUN,
	FLAG_STAND,
	FLAG_STAND2RUN,

	MAX_TOTALANIMATIONS
} animNumber_t;


typedef struct animation_s {
	int		firstFrame;
	int		numFrames;
	int		loopFrames;			// 0 to numFrames
	int		frameLerp;			// msec between frames
	int		initialLerp;		// msec to get to first frame
	int		reversed;			// true if animation is reversed
	int		flipflop;			// true if animation should flipflop back to base
} animation_t;


// flip the togglebit every time an animation
// changes so a restart of the same anim can be detected
#define	ANIM_TOGGLEBIT		128


typedef enum {
	TEAM_FREE,
	TEAM_RED,
	TEAM_BLUE,
	TEAM_SPECTATOR,

	TEAM_NUM_TEAMS
} team_t;

// Time between location updates
#define TEAM_LOCATION_UPDATE_TIME		1000

// How many players on the overlay
#define TEAM_MAXOVERLAY		32

//team task
typedef enum {
	TEAMTASK_NONE,
	TEAMTASK_OFFENSE, 
	TEAMTASK_DEFENSE,
	TEAMTASK_PATROL,
	TEAMTASK_FOLLOW,
	TEAMTASK_RETRIEVE,
	TEAMTASK_ESCORT,
	TEAMTASK_CAMP
} teamtask_t;

// means of death
typedef enum {
	MOD_UNKNOWN,
	MOD_SHOTGUN,
	MOD_GAUNTLET,
	MOD_MACHINEGUN,
	MOD_GRENADE,
	MOD_GRENADE_SPLASH,
	MOD_ROCKET,
	MOD_ROCKET_SPLASH,
	MOD_PLASMA,
	MOD_PLASMA_SPLASH,
	MOD_RAILGUN,
	MOD_LIGHTNING,
	MOD_BFG,
	MOD_BFG_SPLASH,
	MOD_WATER,
	MOD_SLIME,
	MOD_LAVA,
	MOD_CRUSH,
	MOD_TELEFRAG,
	MOD_FALLING,
	MOD_SUICIDE,
	MOD_TARGET_LASER,
	MOD_TRIGGER_HURT,
#ifdef MISSIONPACK
	MOD_NAIL,
	MOD_CHAINGUN,
	MOD_PROXIMITY_MINE,
	MOD_KAMIKAZE,
	MOD_JUICED,
#endif
	MOD_GRAPPLE,
	MOD_BLUNDER,	// broadside
	MOD_HARPOON,
	MOD_KEG,
	MOD_CANNON,
	MOD_SHARK,
	MOD_FLYING,				// hit by a player from a cannon
	MOD_KRAKEN,
	MOD_POWDER,
	MOD_MAROONED,
	MOD_BOARDER,
	MOD_CROWS,
	MOD_ECHO,
	MOD_GEODE,
	MOD_ICICLE,
	MOD_PLANK,
	MOD_WHIP,
	MOD_FLUNG,				// a barrel, thrown by the whip
	MOD_STORM,
	MOD_DOLL,
	MOD_MIRROR,
	MOD_HUT
} meansOfDeath_t;


//---------------------------------------------------------

// gitem_t->type
typedef enum {
	IT_BAD,
	IT_WEAPON,				// EFX: rotate + upscale + minlight
	IT_AMMO,				// EFX: rotate
	IT_ARMOR,				// EFX: rotate + minlight
	IT_HEALTH,				// EFX: static external sphere + rotating internal
	IT_POWERUP,				// instant on, timer based
							// EFX: rotate + external ring that rotates
	IT_HOLDABLE,			// single use, holdable item
							// EFX: rotate + bob
	IT_PERSISTANT_POWERUP,
	IT_TEAM
} itemType_t;

#define MAX_ITEM_MODELS 4

typedef struct gitem_s {
	char		*classname;	// spawning name
	char		*pickup_sound;
	char		*world_model[MAX_ITEM_MODELS];

	char		*icon;
	char		*pickup_name;	// for printing on pickup

	int			quantity;		// for ammo how much, or duration of powerup
	itemType_t  giType;			// IT_* flags

	int			giTag;

	char		*precaches;		// string of all models and images this item will use
	char		*sounds;		// string of all sounds this item will use
} gitem_t;

// included in both the game dll and the client
extern	gitem_t	bg_itemlist[];
extern	int		bg_numItems;

gitem_t	*BG_FindItem( const char *pickupName );
gitem_t	*BG_FindItemForWeapon( weapon_t weapon );
gitem_t	*BG_FindItemForPowerup( powerup_t pw );
gitem_t	*BG_FindItemForHoldable( holdable_t pw );
#define	ITEM_INDEX(x) ((x)-bg_itemlist)

qboolean	BG_CanItemBeGrabbed( int gametype, const entityState_t *ent, const playerState_t *ps );


// g_dmflags->integer flags
#define	DF_NO_FALLING			8
#define DF_FIXED_FOV			16
#define	DF_NO_FOOTSTEPS			32

// content masks
#define	MASK_ALL				(-1)
#define	MASK_SOLID				(CONTENTS_SOLID)
#define	MASK_PLAYERSOLID		(CONTENTS_SOLID|CONTENTS_PLAYERCLIP|CONTENTS_BODY)
#define	MASK_DEADSOLID			(CONTENTS_SOLID|CONTENTS_PLAYERCLIP)
#define	MASK_WATER				(CONTENTS_WATER|CONTENTS_LAVA|CONTENTS_SLIME)
#define	MASK_OPAQUE				(CONTENTS_SOLID|CONTENTS_SLIME|CONTENTS_LAVA)
#define	MASK_SHOT				(CONTENTS_SOLID|CONTENTS_BODY|CONTENTS_CORPSE)


//
// entityState_t->eType
//
typedef enum {
	ET_GENERAL,
	ET_PLAYER,
	ET_ITEM,
	ET_MISSILE,
	ET_MOVER,
	ET_BEAM,
	ET_PORTAL,
	ET_SPEAKER,
	ET_PUSH_TRIGGER,
	ET_TELEPORT_TRIGGER,
	ET_INVISIBLE,
	ET_GRAPPLE,				// grapple hooked on wall
	ET_TEAM,

	ET_SHIPGUN,				// broadside: a gun of a ship. time = last shot, time2 = the crew fires it then
	ET_SHIPROPE,			// otherEntityNum = who hangs on it, time = when they let go, origin2 = where the end was then
	ET_HARPOON,				// stuck in something. otherEntityNum = whose, otherEntityNum2 = in whom
	ET_SHARK,
	ET_BREAKABLE,			// generic1 = BREAK_*, frame = 1: broken
	ET_POWDER,				// on the deck, from origin to origin2. time2 = burns since then
	ET_TREASURE,			// the X (only whoever has the map gets it)
	ET_TENTACLE,			// see g_kraken.c
	ET_MOUTH,
	ET_GHOST,
	ET_BOARDER,
	ET_CROW,				// frame = 1: comes down at somebody
	ET_CRYSTAL,				// of a geode. angles = where it grows to, time = since when
	ET_PLANK,				// origin2 = half its size, otherEntityNum2 = what it's part of. frame = 1: in otherEntityNum
	ET_MIRROR,				// a copy of clientNum

	ET_EVENTS				// any of the EV_* events can be added freestanding
							// by setting eType to ET_EVENTS + eventNum
							// this avoids having to set eFlags and eventNum
} entityType_t;



void	BG_EvaluateTrajectory( const trajectory_t *tr, int atTime, vec3_t result );
void	BG_EvaluateTrajectoryDelta( const trajectory_t *tr, int atTime, vec3_t result );

void	BG_AddPredictableEventToPlayerstate( int newEvent, int eventParm, playerState_t *ps );

void	BG_TouchJumpPad( playerState_t *ps, entityState_t *jumppad );

void	BG_PlayerStateToEntityState( playerState_t *ps, entityState_t *s, qboolean snap );
void	BG_PlayerStateToEntityStateExtraPolate( playerState_t *ps, entityState_t *s, int time, qboolean snap );

qboolean	BG_PlayerTouchesItem( playerState_t *ps, entityState_t *item, int atTime );


#define ARENAS_PER_TIER		4
#define MAX_ARENAS			1024
#define	MAX_ARENAS_TEXT		8192

#define MAX_BOTS			1024
#define MAX_BOTS_TEXT		8192


// Kamikaze

// 1st shockwave times
#define KAMI_SHOCKWAVE_STARTTIME		0
#define KAMI_SHOCKWAVEFADE_STARTTIME	1500
#define KAMI_SHOCKWAVE_ENDTIME			2000
// explosion/implosion times
#define KAMI_EXPLODE_STARTTIME			250
#define KAMI_IMPLODE_STARTTIME			2000
#define KAMI_IMPLODE_ENDTIME			2250
// 2nd shockwave times
#define KAMI_SHOCKWAVE2_STARTTIME		2000
#define KAMI_SHOCKWAVE2FADE_STARTTIME	2500
#define KAMI_SHOCKWAVE2_ENDTIME			3000
// radius of the models without scaling
#define KAMI_SHOCKWAVEMODEL_RADIUS		88
#define KAMI_BOOMSPHEREMODEL_RADIUS		72
// maximum radius of the models during the effect
#define KAMI_SHOCKWAVE_MAXRADIUS		1320
#define KAMI_BOOMSPHERE_MAXRADIUS		720
#define KAMI_SHOCKWAVE2_MAXRADIUS		704

