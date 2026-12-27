/*
broadside: the two ships.

Each ship is a func_ship (maps/broadside.py) that carries everything: people, things that lie
around, its guns, its ropes, the places where you start. What hits the hull hurts it. The more it's
hurt the deeper it lies, and the higher the water stands inside. When there's nothing left it goes
down for good, and a while later the next ship takes its place. While one of them is
gone the other one can't sink, so that there's always somewhere to stand: it puts in at an island,
is pumped dry there (but not repaired), and sails on. Out at sea the next ship waits for it.

Where they are and where it's wet: bg_ships.c. What you see and hear: cgame/cg_ships.c
*/
#include "g_local.h"

#define SHIP_HEALTH		1300.0f
#define HURT_BALL		46		// a ball from a gun that somebody fires
#define HURT_CREW		24		// ... that the crew fires
#define SPARE			0.90f	// so much can be broken at most while the other ship is gone
#define SINK_SPEED		10.0f	// a second
#define DROWNED			( SHIP_QUARTER + 26 )	// so deep the last deck is under water
#define DIVE			1800	// and here nothing sticks out any more
#define SAIL_FROM		7000
#define SAIL_TIME		19000
#define ISLE_FROM		7200	// so far ahead you see the island first
#define CAVE_FROM		9800	// (a mountain)
#define ISLE_SPEED		420.0f	// under full sail
#define ISLE_SLOWS		14000	// ms
#define ISLE_WARNS		15000	// before the ship sails again
#define ISLE_FAR		4600	// what lies on it isn't there yet
#define ISLE_LAST		10000	// ms before the ship sails: nobody starts on the island any more
#define ISLE_WAITS		5000	// ms from a ship that's gone until the other one sees land
#define PUMPED			10		// so deep at most lies a ship at an island, or the piers would end above it
#define SHIP_SCORE		2		// for whoever hurt it most

#define MAX_SHIPGUNS	24
#define BREAKS_AT		420		// a ball breaks something off that isn't further away
#define BIT_BIG			2		// a mast (kind): only the kraken bites that off
#define MAX_SHIPROPES	8
#define MAX_SHARKS		3
#define SHARK_AFTER		5500	// ms in the sea before they come
#define SHARK_SPEED		340
#define SHARK_BITE		45

typedef struct {
	gentity_t	*hull, *flood, *gate, *lever, *bit[MAX_BITS];
	int			kind[MAX_BITS], gone[3], numBits;	// of the pieces (kind: broadside.py, bit())
	qboolean	eaten;
	int			contents;
	int			since;			// in this state
	float		broken;			// 0 - 1
	float		sunk;			// how deep, units
	float		deep;			// and how deep it wants to be
	float		by[MAX_CLIENTS];
	int			name;
	int			nextCrew, nextCreak;
	int			gateShut;		// until then
	qboolean	leverHeld;
	int			warned;
} ship_t;

static ship_t		ships[3];			// (the third is the island)
static gentity_t	*sea;
static int			isle, isleSince;	// ISLE_NONE ...
static gentity_t	*guns[MAX_SHIPGUNS], *ropes[MAX_SHIPROPES], *sharks[MAX_SHARKS];
static int			numGuns, numRopes;
static gentity_t	*lands[LANDS];		// ships[2].hull = the one whose turn it is
static int			landContents[LANDS], nextLand;
static qboolean		things;				// what lies on the island is there
static qboolean		liveOld;			// it was saved by a version before the ships had pieces
static int			frames;				// since the start
static int			liveSince;			// a new version during the match, then

const char	*shipNames[] = { "Black Marlin", "Rusty Mermaid", "Widow's Grin", "Salty Kraken", "Gilded Rat", "Drowned Duke", "Crimson Gull", "Leaky Lady",
	"Broken Compass", "Sea Goat", "Last Laugh", "Mad Oyster" };		// (cg_ships.c has the same list)
#define NUM_NAMES		12

// ------------------------------------------------------------ from the map

/*QUAKED func_ship (0 .5 .8) ?
"ship"	0 or 1
"land"	which one of the places where a ship puts in (part isle)
"part"	hull, flood, gate, lever or bit; sea or isle
"count"	which bit, "kind" what it is
*/
void SP_func_ship( gentity_t *ent ) {
	static const char	*names[] = { "", "hull", "flood", "", "gate", "lever", "bit", "sea", "isle" };
	char	*part;
	int		i, k, ship;
	ship_t	*s;

	G_SpawnInt( "ship", "0", &ship );
	G_SpawnString( "part", "hull", &part );
	s = &ships[ship & 1];
	trap_SetBrushModel( ent, ent->model );
	for ( i = 1 ; i < 8 && Q_stricmp( part, names[i] ) ; i++ ) {
	}
	ent->s.eType = ET_MOVER;
	ent->s.generic1 = i + ( ship & 1 ? 16 : 0 );
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN | SVF_BROADCAST;
	ent->ship = ( ship & 1 ) + 1;
	ent->classname = "func_ship";
	ent->moverState = MOVER_1TO2;		// (never something that opens when it's shot)
	switch ( i ) {
	case PART_SEA:
		sea = ent;
		ent->s.generic1 = i;
		ent->ship = 0;
		ent->r.contents = 0;
		ent->s.apos.trType = TR_COURSE;
		ent->s.apos.trDelta[0] = ent->s.apos.trDelta[1] = SAIL_SPEED;
		break;
	case PART_ISLE:
		G_SpawnInt( "land", "0", &k );
		k = k < 0 || k >= LANDS ? 0 : k;
		ent->s.generic1 = i + 16 * k;
		ent->ship = 3;
		ent->land = k;
		lands[k] = ent;
		landContents[k] = ent->r.contents;
		if ( !k ) {
			ships[2].hull = ent;
			ships[2].contents = ent->r.contents;
		}
		// (at first where it was made: what lies on it falls to the ground there)
		G_SetOrigin( ent, ent->s.origin );
		break;
	case PART_HULL:
		s->hull = ent;
		s->contents = ent->r.contents;
		break;
	case PART_FLOOD:
		s->flood = ent;
		ent->r.contents = 0;
		break;
	case PART_GATE:
		s->gate = ent;
		break;
	case PART_LEVER:
		s->lever = ent;
		break;
	default:
		G_SpawnInt( "count", "0", &k );
		k = k < 0 || k >= MAX_BITS ? 0 : k;
		s->bit[k] = ent;
		G_SpawnInt( "kind", "0", &s->kind[k] );
		if ( k >= s->numBits ) {
			s->numBits = k + 1;
		}
		ent->shipBit = k + 1;
		ent->count = ent->r.contents;
		ent->s.eType = ET_GENERAL;
		ent->s.groundEntityNum = ENTITYNUM_NONE;
		ent->r.svFlags = SVF_USE_CURRENT_ORIGIN | SVF_NOCLIENT;
		break;
	}
	if ( ent->shipBit ) {
		trap_UnlinkEntity( ent );	// (see LinkBit)
	} else {
		trap_LinkEntity( ent );
	}
}

/*QUAKED misc_shipgun (0 .5 .8) (-16 -16 0) (16 16 32)
"angle"	where it points
*/
void SP_misc_shipgun( gentity_t *ent ) {
	int		ship;

	G_SpawnInt( "ship", "0", &ship );
	if ( numGuns >= MAX_SHIPGUNS ) {
		G_FreeEntity( ent );
		return;
	}
	guns[numGuns++] = ent;
	ent->ship = ship + 1;
	VectorCopy( ent->s.origin, ent->shipOffset );
	ent->s.eType = ET_SHIPGUN;
	ent->s.generic1 = ship;
	ent->s.angles[YAW] = ship ? 180 : 0;
	ent->s.time = -10000;
	ent->s.otherEntityNum = ENTITYNUM_NONE;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN | SVF_BROADCAST;
	VectorSet( ent->r.mins, -30, -30, 0 );
	VectorSet( ent->r.maxs, 30, 30, 40 );
	G_SetOrigin( ent, ent->s.origin );
	VectorCopy( ent->s.angles, ent->s.apos.trBase );
	trap_LinkEntity( ent );
}

/*QUAKED misc_shiprope (0 .5 .8) (-4 -4 -4) (4 4 4)
the upper end of a rope to the other ship
*/
void SP_misc_shiprope( gentity_t *ent ) {
	int		ship;

	G_SpawnInt( "ship", "0", &ship );
	if ( numRopes >= MAX_SHIPROPES ) {
		G_FreeEntity( ent );
		return;
	}
	ropes[numRopes++] = ent;
	ent->ship = ship + 1;
	VectorCopy( ent->s.origin, ent->shipOffset );
	ent->s.eType = ET_SHIPROPE;
	ent->s.generic1 = ship;
	ent->s.otherEntityNum = ENTITYNUM_NONE;
	ent->s.time = -10000;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN | SVF_BROADCAST;
	G_SetOrigin( ent, ent->s.origin );
	trap_LinkEntity( ent );
}

// before the map is read (g_main.c calls G_ShipsInit after it)
void G_ShipsClear( void ) {
	memset( ships, 0, sizeof( ships ) );
	memset( bg_ships, 0, sizeof( bg_ships ) );
	memset( sharks, 0, sizeof( sharks ) );
	memset( lands, 0, sizeof( lands ) );
	numGuns = numRopes = 0;
	liveSince = 0;
	frames = 0;
	things = qfalse;
	nextLand = LAND_CAVE;
	bg_land = 0;
	sea = NULL;
	isle = ISLE_NONE;
	bg_sailing = 1;
}

gentity_t *G_ShipHull( int ship ) {
	return ships[ship].hull;
}

float G_ShipWhole( int ship ) {
	return bg_ships[ship].state == SHIP_AFLOAT ? 1 - ships[ship].broken : 0;
}

// ------------------------------------------------------------ where everything is

int G_ShipsPointContents( const vec3_t p, int passEntityNum ) {
	return BG_ShipContents( p, trap_PointContents( p, passEntityNum ) );
}

/*
How deep it lies, and how high the water stands inside (in its own numbers), when so much is broken.
First it comes through the ports of the gun deck, then the main deck gets wet
*/
static float Along( float broken, const float table[][2] ) {
	int		i;

	for ( i = 0 ; table[i + 1][0] < broken && table[i + 1][0] < 1 ; i++ ) {
	}
	return table[i][1] + ( table[i + 1][1] - table[i][1] ) * ( broken - table[i][0] ) / ( table[i + 1][0] - table[i][0] );
}

static const float	deepAt[][2] = { { 0, 0 }, { .25f, 21 }, { .5f, 48 }, { .75f, 138 }, { .95f, 234 }, { 1, 249 } };
static const float	floodAt[][2] = { { 0, -40 }, { .3f, 20 }, { .45f, 38 }, { .56f, 58 }, { .75f, 126 }, { .95f, 228 }, { 1, 249 } };

static void Hold( gentity_t *ent, const vec3_t offset, const trajectory_t *tr ) {
	ent->s.pos = *tr;
	VectorAdd( tr->trBase, offset, ent->s.pos.trBase );
}

static void SetHull( ship_t *s, int type, const vec3_t base, const vec3_t delta, int msec ) {
	trajectory_t	*tr = &s->hull->s.pos;

	tr->trType = type;
	tr->trTime = level.time;
	tr->trDuration = msec;
	VectorCopy( base, tr->trBase );
	VectorCopy( delta, tr->trDelta );
}

// something that isn't a player goes with its ship
// The server tells everybody who joins about all the things that were there after its first frames. With the pieces of
// the ships that's too much for one message (nobody could join): they come a moment later, nobody needs to hear of them
static void LinkBit( gentity_t *ent ) {
	if ( frames >= 9 ) {
		trap_LinkEntity( ent );
	}
}

/*
The same for everything that lies about, from G_RunFrame when all of it has run: guns, boxes, barrels, posts. With all four
places in the map that alone filled the message, and a new version stopped the server when it told the players again
*/
void G_LateLinks( void ) {
	static byte		late[MAX_GENTITIES];
	int				i;
	gentity_t		*e;

	if ( frames <= 1 ) {
		memset( late, 0, sizeof( late ) );
	}
	if ( frames > 9 ) {
		return;
	}
	for ( i = MAX_CLIENTS, e = g_entities + i ; i < level.num_entities ; i++, e++ ) {
		if ( !e->inuse || ( e->s.eType != ET_ITEM && e->s.eType != ET_BREAKABLE && e->s.eType != ET_TREASURE && e->s.eType != ET_PLANK && e->s.eType != ET_CRYSTAL && e->s.eType != ET_POWDER ) ) {
			continue;
		}
		if ( frames < 9 ) {
			if ( e->r.linked ) {
				late[i] = 1;
				trap_UnlinkEntity( e );
			}
		} else if ( late[i] && !e->r.linked ) {
			trap_LinkEntity( e );
		}
	}
}

static void Carry( gentity_t *ent, ship_t *s ) {
	vec3_t	was;

	if ( G_HutCarries( ent ) ) {
		return;			// (it walks: g_mire.c)
	}
	Hold( ent, ent->shipOffset, &s->hull->s.pos );
	VectorCopy( ent->r.currentOrigin, was );
	BG_EvaluateTrajectory( &ent->s.pos, level.time, ent->r.currentOrigin );
	VectorCopy( ent->r.currentOrigin, ent->s.origin );
	if ( ent->r.linked && !VectorCompare( was, ent->r.currentOrigin ) ) {
		if ( ent->shipBit ) {
		LinkBit( ent );
	} else {
		trap_LinkEntity( ent );
	}
	}
}

// (from G_RunItem) qtrue = that one belongs to a ship, no falling for it
qboolean G_ShipsRide( gentity_t *ent ) {
	if ( !ent->ship ) {
		return qfalse;
	}
	if ( !ent->shipHidden ) {
		G_RunThink( ent );
	}
	return qtrue;
}

static void HideThings( int ship, qboolean hide ) {
	int			i;
	gentity_t	*ent;

	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( !ent->inuse || ent->ship != ship + 1 || ( ship == 2 && ent->land != bg_land && !hide ) ) {
			continue;
		}
		if ( ent->s.eType == ET_BREAKABLE ) {
			G_DeckHide( ent, hide );
			continue;
		}
		if ( ent->s.eType == ET_MOVER && ( ent->s.generic1 & 15 ) == PART_WRECK ) {
			G_WreckHide( ent, hide );
			continue;
		}
		if ( ent->s.eType == ET_MOVER && ( ent->s.generic1 & 15 ) == PART_HUT ) {
			G_HutHide( ent, hide );
			continue;
		}
		if ( ent->s.eType == ET_POWDER || ent->s.eType == ET_CRYSTAL || ent->s.eType == ET_PLANK || ( ent->s.eType == ET_MISSILE && hide ) ) {
			ent->think = G_FreeEntity;
			ent->nextthink = level.time + 1;
			continue;
		}
		if ( ent->s.eType != ET_ITEM ) {
			continue;
		}
		if ( ent->flags & FL_DROPPED_ITEM ) {
			if ( hide ) {
				ent->think = G_FreeEntity;		// gone with the ship
				ent->nextthink = level.time + 1;
			}
			continue;
		}
		if ( hide ) {
			ent->shipHidden = qtrue;
			ent->r.svFlags |= SVF_NOCLIENT;
			ent->s.eFlags |= EF_NODRAW;
			ent->r.contents = 0;
			ent->unlinkAfterEvent = qfalse;
		} else if ( ent->shipHidden ) {
			ent->shipHidden = qfalse;
			ent->nextthink = 0;
			if ( ent->item->giType == IT_POWERUP ) {
				ent->think = RespawnItem;		// not right away
				ent->nextthink = level.time + 20000;
			} else {
				RespawnItem( ent );
			}
		}
	}
}

// ------------------------------------------------------------ the pieces

static void TellBits( ship_t *s ) {
	if ( s->bit[0] ) {
		s->hull->s.time = s->gone[0];
		s->hull->s.time2 = s->gone[1];
		s->hull->s.powerups = s->gone[2];
		s->hull->s.otherEntityNum = s->bit[0]->s.modelindex;
		s->hull->s.legsAnim = s->numBits;
	}
}

static qboolean BitGone( const ship_t *s, int i ) {
	return ( s->gone[i >> 5] >> ( i & 31 ) ) & 1;
}

// what's still there can be bumped into, unless the whole ship is under water
static void BitsThere( ship_t *s, qboolean lost ) {
	int		i;

	for ( i = 0 ; i < s->numBits ; i++ ) {
		if ( s->bit[i] ) {
			s->bit[i]->r.contents = lost || BitGone( s, i ) ? 0 : s->bit[i]->count;
			LinkBit( s->bit[i] );
		}
	}
	TellBits( s );
}

static void BitOff( ship_t *s, int i ) {
	int			k;
	gentity_t	*e, *bit = s->bit[i];

	s->gone[i >> 5] |= 1 << ( i & 31 );
	bit->r.contents = 0;
	LinkBit( bit );
	TellBits( s );
	for ( k = MAX_CLIENTS, e = g_entities + k ; k < level.num_entities ; k++, e++ ) {
		if ( e->inuse && e->item && e->s.eType == ET_ITEM && e->s.groundEntityNum == bit->s.number && ( e->flags & FL_DROPPED_ITEM ) ) {
			e->s.groundEntityNum = ENTITYNUM_NONE;		// (it lay on it)
			e->ship = 0;
			e->s.pos.trType = TR_GRAVITY;
			e->s.pos.trTime = level.time;
			VectorCopy( e->r.currentOrigin, e->s.pos.trBase );
			VectorClear( e->s.pos.trDelta );
		}
	}
}

/*
Something heavy hit the ship at this place: the piece it hit breaks off, or else the closest one.
hit = the entity it ran into. qfalse = nothing left there
*/
qboolean G_ShipBreak( int ship, const vec3_t at, float range, int hit ) {
	ship_t		*s = &ships[ship];
	int			i, k, best = -1;
	gentity_t	*bit;
	float		d, dist;

	if ( bg_ships[ship].state != SHIP_AFLOAT && bg_ships[ship].state != SHIP_GOING ) {
		return qfalse;
	}
	for ( i = 0 ; i < s->numBits ; i++ ) {
		bit = s->bit[i];
		if ( !bit || BitGone( s, i ) || s->kind[i] == BIT_BIG ) {
			continue;
		}
		dist = 0;
		for ( k = 0 ; k < 3 ; k++ ) {
			d = at[k] < bit->r.absmin[k] ? bit->r.absmin[k] - at[k] : at[k] > bit->r.absmax[k] ? at[k] - bit->r.absmax[k] : 0;
			dist += d * d;
		}
		dist = sqrt( dist );
		if ( s->kind[i] ) {
			dist = dist * 1.4f + 60;		// (sails take up a lot of room)
		}
		if ( bit->s.number == hit ) {
			best = i;
			break;
		}
		if ( dist < range ) {
			range = dist;
			best = i;
		}
	}
	if ( best < 0 ) {
		return qfalse;
	}
	BitOff( s, best );
	return qtrue;
}

// the jaws are shut: everything that sticks out of them comes off, the masts as well
static void BiteOff( int ship ) {
	ship_t	*s = &ships[ship];
	int		i;

	for ( i = 0 ; i < s->numBits ; i++ ) {
		if ( s->bit[i] && !BitGone( s, i ) && ( s->bit[i]->r.absmin[2] + s->bit[i]->r.absmax[2] ) * 0.5f > 10 ) {
			BitOff( s, i );
		}
	}
}

// trap_Trace for players: a piece of a ship is the ship (that's what they stand on)
void G_ShipTrace( trace_t *results, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, int passEntityNum, int contentmask ) {
	trap_Trace( results, start, mins, maxs, end, passEntityNum, contentmask );
	if ( results->entityNum < ENTITYNUM_MAX_NORMAL && g_entities[results->entityNum].shipBit ) {
		results->entityNum = ships[g_entities[results->entityNum].ship - 1].hull->s.number;
	}
}

// a small line in the corner. Nothing big across the screen: things just happen
void G_ShipSay( const char *text ) {
	trap_SendServerCommand( -1, va( "print \"%s\n\"", text ) );
}

static void SetState( int ship, int state ) {
	ship_t	*s = &ships[ship];

	bg_ships[ship].state = state;
	s->since = level.time;
	s->hull->s.weapon = state;
	s->hull->r.contents = state == SHIP_LOST ? 0 : s->contents;
	trap_LinkEntity( s->hull );
	if ( s->gate ) {
		s->gate->r.contents = state == SHIP_LOST ? 0 : CONTENTS_SOLID;
		trap_LinkEntity( s->gate );
	}
	if ( ship < 2 ) {
		BitsThere( s, state == SHIP_LOST );
	}
}

static int NewName( int not1, int not2 ) {
	int		n;

	do {
		n = rand() % NUM_NAMES;
	} while ( n == not1 || n == not2 );
	return n;
}

static void Whole( int ship ) {
	ship_t	*s = &ships[ship];

	s->broken = s->sunk = s->deep = 0;
	s->eaten = qfalse;
	s->warned = 0;
	memset( s->by, 0, sizeof( s->by ) );
	memset( s->gone, 0, sizeof( s->gone ) );
	BitsThere( s, qfalse );
	s->nextCrew = level.time + 6000 + rand() % 6000;
}

void G_ShipsInit( void ) {
	int		i;

	if ( !ships[0].hull || !ships[1].hull ) {
		return;
	}
	ships[0].name = NewName( -1, -1 );
	ships[1].name = NewName( ships[0].name, -1 );
	for ( i = 0 ; i < 2 ; i++ ) {
		Whole( i );
		SetState( i, SHIP_AFLOAT );
		VectorSet( ships[i].flood->r.currentOrigin, 0, 0, -40 );
		ships[i].hull->s.otherEntityNum2 = ships[i].name;
	}
	for ( i = 0 ; i < 2 ; i++ ) {
		if ( ships[i].gate ) {
			trap_UnlinkEntity( ships[i].gate );		// (it stands open in a moment)
		}
	}
	G_ShoreForBots( qtrue );
	G_MireForBots( qtrue );
	G_ShipBotInit();
	G_ShoreForBots( qfalse );
	G_MireForBots( qfalse );
	for ( i = 0 ; i < 2 ; i++ ) {
		if ( ships[i].gate ) {
			trap_LinkEntity( ships[i].gate );
		}
	}
}

// ------------------------------------------------------------ hurting them

static void GoDown( int ship ) {
	ship_t		*s = &ships[ship];
	gentity_t	*te, *best = NULL;
	int			i;
	float		most = SHIP_HEALTH * 0.12f;

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( s->by[i] > most && g_entities[i].inuse && g_entities[i].client && g_entities[i].client->pers.connected == CON_CONNECTED ) {
			most = s->by[i];
			best = &g_entities[i];
		}
	}
	SetState( ship, SHIP_GOING );
	te = G_TempEntity( vec3_origin, EV_SHIP_DOWN );
	te->s.generic1 = ship;
	te->r.svFlags |= SVF_BROADCAST;
	if ( best ) {
		AddScore( best, best->client->ps.origin, SHIP_SCORE );
		G_ShipSay( va( "%s" S_COLOR_WHITE " sank the %s! +%i", best->client->pers.netname, shipNames[s->name], SHIP_SCORE ) );
	} else {
		G_ShipSay( va( "The %s is going down!", shipNames[s->name] ) );
	}
	G_LogPrintf( "ShipDown: %i %s by %i after %i\n", ship, shipNames[s->name], best ? best->s.number : -1, level.time );
}

void G_ShipsHurt( int ship, float damage, gentity_t *by, const vec3_t at ) {
	ship_t		*s = &ships[ship];

	if ( !s->hull || bg_ships[ship].state != SHIP_AFLOAT || level.intermissiontime ) {
		return;
	}
	if ( by && by->client ) {
		if ( g_gametype.integer >= GT_TEAM && !g_friendlyFire.integer && by->client->sess.sessionTeam == ( ship ? TEAM_BLUE : TEAM_RED ) ) {
			return;			// your own
		}
		s->by[by->s.number] += damage;
	}
	s->broken += damage / SHIP_HEALTH;
	if ( bg_ships[!ship].state != SHIP_AFLOAT && s->broken > SPARE ) {
		s->broken = SPARE;
	}
	if ( s->broken >= 1 ) {
		s->broken = 1;
		GoDown( ship );
	} else if ( s->broken > 0.75f && s->warned < 2 ) {
		s->warned = 2;
		trap_SendServerCommand( -1, va( "print \"The %s is almost done for!\n\"", shipNames[s->name] ) );
	} else if ( s->broken > 0.4f && s->warned < 1 ) {
		s->warned = 1;
		trap_SendServerCommand( -1, va( "print \"The %s is taking on water!\n\"", shipNames[s->name] ) );
	}
}

// any explosion. (It doesn't hurt the ship: only the ships' own guns, the kraken and the undead do that)
void G_ShipsBlast( const vec3_t at, float damage, float radius, gentity_t *attacker, int mod ) {
	if ( mod == MOD_KEG ) {
		G_DeckBlast( at, radius, attacker );
	}
}

// whoever gets thrown into the sea by somebody dies by them
void G_ShipsThrown( gentity_t *targ, gentity_t *attacker ) {
	if ( attacker && attacker->client && attacker != targ && !OnSameTeam( targ, attacker ) ) {
		targ->client->pushedBy = attacker->s.number;
		targ->client->pushedTime = level.time + 9000;
	}
}

// ------------------------------------------------------------ the guns

static void FireShipGun( gentity_t *gun, gentity_t *by, const vec3_t angles, int damage ) {
	gentity_t	*ball, *te;
	vec3_t		dir, at;

	AngleVectors( angles, dir, NULL, NULL );
	VectorCopy( gun->r.currentOrigin, at );
	at[2] += SHIPGUN_AXLE;
	VectorMA( at, 40, dir, at );
	ball = G_Spawn();
	ball->classname = "cannonball";
	ball->s.eType = ET_MISSILE;
	ball->s.weapon = WP_ROCKET_LAUNCHER;
	ball->s.generic1 = MISSILE_BALL;
	ball->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ball->r.ownerNum = by ? by->s.number : ENTITYNUM_WORLD;
	ball->parent = by ? by : &g_entities[ENTITYNUM_WORLD];
	ball->count = by != NULL;
	ball->damage = damage;
	ball->splashDamage = damage * 0.8f;
	ball->splashRadius = 130;
	ball->methodOfDeath = ball->splashMethodOfDeath = MOD_CANNON;
	ball->clipmask = MASK_SHOT;
	ball->think = G_FreeEntity;
	ball->nextthink = level.time + 5000;
	ball->s.pos.trType = TR_GRAVITY;
	ball->s.pos.trDuration = BALL_GRAVITY;
	ball->s.pos.trTime = level.time;
	VectorCopy( at, ball->s.pos.trBase );
	VectorScale( dir, BALL_SPEED, ball->s.pos.trDelta );
	SnapVector( ball->s.pos.trDelta );
	VectorCopy( at, ball->r.currentOrigin );
	trap_LinkEntity( ball );

	gun->s.time = level.time;
	gun->s.time2 = 0;
	te = G_TempEntity( at, EV_SHIPGUN_FIRE );
	te->s.eventParm = DirToByte( dir );
	te->r.svFlags |= SVF_BROADCAST;
}

/*
A ball hit something, or the sea
*/
void G_BallImpact( gentity_t *ball, trace_t *tr ) {
	gentity_t	*other = &g_entities[tr->entityNum], *by = ball->parent;
	vec3_t		v;
	int			ship;

	BG_EvaluateTrajectoryDelta( &ball->s.pos, level.time, v );
	ball->s.eType = ET_GENERAL;
	ball->freeAfterEvent = qtrue;
	SnapVectorTowards( tr->endpos, ball->s.pos.trBase );
	G_SetOrigin( ball, tr->endpos );
	ball->s.generic1 = other->client ? 1 : tr->entityNum == ENTITYNUM_NONE ? 2 : 0;
	ball->r.svFlags |= SVF_BROADCAST;
	G_AddEvent( ball, EV_BALL_HIT, DirToByte( tr->plane.normal ) );
	trap_LinkEntity( ball );
	if ( ball->s.generic1 == 2 ) {
		return;
	}
	if ( other->takedamage ) {
		G_Damage( other, ball, by, v, tr->endpos, ball->damage, 0, MOD_CANNON );
	}
	G_RadiusDamage( tr->endpos, by, ball->splashDamage, ball->splashRadius, other, MOD_CANNON );
	ship = BG_ShipAt( tr->endpos, 30 );
	if ( ship >= 0 && !other->client && other->s.eType != ET_BOARDER ) {
		G_ShipsHurt( ship, ball->count ? HURT_BALL : HURT_CREW, by, tr->endpos );
		G_ShipBreak( ship, tr->endpos, BREAKS_AT, tr->entityNum );
	}
}

// where you stand to fire it
static void GunStand( const gentity_t *gun, vec3_t out ) {
	VectorCopy( gun->r.currentOrigin, out );
	out[0] += gun->s.generic1 ? SHIPGUN_BACK : -SHIPGUN_BACK;
	out[2] += 24;
}

// the nearest one that's free, for a bot
gentity_t *G_ShipGunFor( gentity_t *player, vec3_t stand ) {
	int			i;
	float		d, best = 1200;
	gentity_t	*gun = NULL;
	vec3_t		at;

	for ( i = 0 ; i < numGuns ; i++ ) {
		if ( guns[i]->s.otherEntityNum != ENTITYNUM_NONE && guns[i]->s.otherEntityNum != player->s.number ) {
			continue;
		}
		GunStand( guns[i], at );
		d = Distance( at, player->r.currentOrigin );
		if ( d < best ) {
			best = d;
			gun = guns[i];
			VectorCopy( at, stand );
		}
	}
	return gun;
}

// (for the bots) at = where you'd stand
qboolean G_ShipGunTaken( const vec3_t at ) {
	int		i;
	vec3_t	v;

	for ( i = 0 ; i < numGuns ; i++ ) {
		GunStand( guns[i], v );
		if ( Distance( v, at ) < 60 ) {
			return guns[i]->s.otherEntityNum != ENTITYNUM_NONE;
		}
	}
	return qtrue;
}

static float Limit( float v, float lo, float hi ) {
	return v < lo ? lo : v > hi ? hi : v;
}

static void OutOfGun( gentity_t *ent ) {
	gentity_t	*gun = ent->client->cannon;
	vec3_t		at;

	ent->client->cannon = NULL;
	ent->client->ps.stats[STAT_HELD] &= ~HELD_CANNON;
	ent->client->ps.eFlags &= ~EF_NODRAW;
	if ( gun ) {
		gun->s.frame = 0;
		if ( ent->health > 0 ) {
			GunStand( gun, at );
			at[2] += 2;
			VectorCopy( at, ent->client->ps.origin );
			VectorCopy( at, ent->r.currentOrigin );
			VectorClear( ent->client->ps.velocity );
			trap_LinkEntity( ent );
		}
	}
}

// somebody is the ball. Jump = out again, attack = off they go
static void SitInGun( gentity_t *gun, gentity_t *ent ) {
	gclient_t	*cl = ent->client;
	vec3_t		angles, dir, at;
	float		yaw, pitch;
	gentity_t	*te;
	trace_t		tr;
	int			ship = gun->ship - 1;

	if ( ent->health <= 0 || cl->sess.sessionTeam == TEAM_SPECTATOR || bg_ships[ship].state == SHIP_LOST || level.time - cl->spaceTime < 250 ) {
		cl->spaceTime = 0;
		OutOfGun( ent );
		return;
	}
	gun->s.frame = 1;
	gun->s.time2 = 0;
	cl->ps.stats[STAT_SHIPGUN] = gun->s.number + 1;
	cl->ps.stats[STAT_HELD] |= HELD_CANNON;
	cl->ps.eFlags |= EF_NODRAW;
	VectorCopy( gun->r.currentOrigin, at );
	at[2] += 34;
	VectorCopy( at, cl->ps.origin );
	VectorClear( cl->ps.velocity );
	VectorCopy( at, ent->r.currentOrigin );
	trap_LinkEntity( ent );
	yaw = Limit( AngleSubtract( cl->ps.viewangles[YAW], gun->s.angles[YAW] ), -40, 40 );
	pitch = Limit( AngleNormalize180( cl->ps.viewangles[PITCH] ), -FLY_UP, SHIPGUN_DOWN );
	VectorSet( angles, pitch - FLY_LIFT, gun->s.angles[YAW] + yaw, 0 );
	VectorSet( gun->s.apos.trBase, Limit( pitch, -SHIPGUN_UP, SHIPGUN_DOWN ), gun->s.angles[YAW] + Limit( yaw, -SHIPGUN_YAW, SHIPGUN_YAW ), 0 );
	if ( !( cl->pers.cmd.buttons & BUTTON_ATTACK ) ) {
		cl->fireLatch = 1;
		return;
	}
	if ( !cl->fireLatch || level.time - gun->s.time < SHIPGUN_RELOAD ) {
		return;
	}
	cl->fireLatch = 0;
	OutOfGun( ent );
	cl->ps.stats[STAT_HELD] |= HELD_TRIGGER;
	AngleVectors( angles, dir, NULL, NULL );
	VectorCopy( gun->r.currentOrigin, at );
	at[0] += gun->s.generic1 ? -FLY_FROM : FLY_FROM;
	at[2] += 34;
	trap_Trace( &tr, at, ent->r.mins, ent->r.maxs, at, ent->s.number, MASK_PLAYERSOLID );
	if ( tr.startsolid ) {
		return;
	}
	VectorCopy( at, cl->ps.origin );
	VectorCopy( at, ent->r.currentOrigin );
	VectorScale( dir, FLY_SPEED, cl->ps.velocity );
	cl->ps.eFlags ^= EF_TELEPORT_BIT;
	cl->ps.groundEntityNum = ENTITYNUM_NONE;
	cl->ps.pm_flags |= PMF_TIME_KNOCKBACK | PMF_JUMP_HELD;
	cl->ps.pm_time = 200;
	cl->ps.stats[STAT_SHIPGUN] = 0;
	cl->flyUntil = level.time + 6000;
	cl->softUntil = level.time + 6000;
	trap_LinkEntity( ent );
	gun->s.time = level.time;
	gun->s.otherEntityNum = ENTITYNUM_NONE;
	te = G_TempEntity( at, EV_SHIPGUN_FIRE );
	te->s.eventParm = DirToByte( dir );
	te->r.svFlags |= SVF_BROADCAST;
	G_AddEvent( ent, EV_FLYING, 0 );
}

// on the way: whoever is in the way
static void Fly( gentity_t *ent ) {
	gclient_t	*cl = ent->client;
	gentity_t	*other;
	int			i;
	vec3_t		d;

	if ( !cl->flyUntil ) {
		return;
	}
	if ( level.time > cl->flyUntil || ent->health <= 0 || cl->rope || cl->tentacle || ent->waterlevel > 1
		|| ( cl->ps.groundEntityNum != ENTITYNUM_NONE && level.time > cl->flyUntil - 5800 ) ) {
		cl->flyUntil = 0;
		cl->softUntil = level.time + 300;
		return;
	}
	for ( i = 0 ; i < level.num_entities ; i++ ) {
		other = &g_entities[i];
		if ( !other->inuse || other == ent || !other->takedamage || other->health <= 0 || !other->r.linked ) {
			continue;
		}
		if ( other->client ) {
			VectorSubtract( other->client->ps.origin, cl->ps.origin, d );
			if ( fabs( d[0] ) > 44 || fabs( d[1] ) > 44 || fabs( d[2] ) > 64 ) {
				continue;
			}
		} else if ( cl->ps.origin[0] + 26 < other->r.absmin[0] || cl->ps.origin[0] - 26 > other->r.absmax[0] || cl->ps.origin[1] + 26 < other->r.absmin[1]
			|| cl->ps.origin[1] - 26 > other->r.absmax[1] || cl->ps.origin[2] + 36 < other->r.absmin[2] || cl->ps.origin[2] - 28 > other->r.absmax[2] ) {
			continue;
		}
		if ( OnSameTeam( ent, other ) ) {
			continue;
		}
		VectorCopy( cl->ps.velocity, d );
		VectorNormalize( d );
		G_Damage( other, ent, ent, d, cl->ps.origin, 400, 0, MOD_FLYING );
		if ( other->client || other->s.eType == ET_TENTACLE ) {
			VectorScale( cl->ps.velocity, 0.35f, cl->ps.velocity );
			G_Damage( ent, ent, ent, NULL, cl->ps.origin, 10, DAMAGE_NO_ARMOR, MOD_CANNON );
			cl->flyUntil = 0;
			cl->softUntil = level.time + 2500;
			return;
		}
	}
}

static void RunGuns( void ) {
	int			i, k;
	gentity_t	*gun, *ent, *gunner;
	vec3_t		at, d, angles;
	float		yaw, pitch, best;
	ship_t		*s;

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		level.clients[i].ps.stats[STAT_SHIPGUN] = 0;
	}
	for ( i = 0 ; i < numGuns ; i++ ) {
		gun = guns[i];
		s = &ships[gun->ship - 1];
		gunner = NULL;
		if ( bg_ships[gun->ship - 1].state == SHIP_LOST || level.intermissiontime ) {
			gun->s.otherEntityNum = ENTITYNUM_NONE;
			gun->s.time2 = 0;
			continue;
		}
		GunStand( gun, at );
		ent = gun->s.otherEntityNum < MAX_CLIENTS ? &g_entities[gun->s.otherEntityNum] : NULL;
		if ( ent && ent->inuse && ent->client && ent->client->cannon == gun ) {
			SitInGun( gun, ent );
			continue;
		}
		gun->s.frame = 0;
		best = 40;
		for ( k = 0, ent = g_entities ; k < level.maxclients ; k++, ent++ ) {
			if ( !ent->inuse || !ent->client || ent->health <= 0 || ent->client->ps.pm_type != PM_NORMAL || ent->client->ps.stats[STAT_SHIPGUN]
				|| ent->client->sess.sessionTeam == TEAM_SPECTATOR || ent->client->rope || ent->client->cannon || ent->waterlevel > 2 ) {
				continue;
			}
			VectorSubtract( ent->client->ps.origin, at, d );
			if ( fabs( d[2] ) > 34 || fabs( d[1] ) > 34 || fabs( d[0] ) > 38 ) {
				continue;
			}
			yaw = AngleSubtract( ent->client->ps.viewangles[YAW], gun->s.angles[YAW] );
			if ( fabs( yaw ) > ( gun->s.otherEntityNum == k ? 48 : 38 ) ) {
				continue;		// busy with something else
			}
			d[2] = 0;
			yaw = VectorLength( d ) - ( gun->s.otherEntityNum == k ? 20 : 0 );
			if ( yaw < best ) {
				best = yaw;
				gunner = ent;
			}
		}
		if ( gunner ) {
			gclient_t	*cl = gunner->client;

			if ( gun->s.otherEntityNum != gunner->s.number ) {
				cl->fireLatch = 0;
			}
			gun->s.otherEntityNum = gunner->s.number;
			gun->s.time2 = 0;
			cl->ps.stats[STAT_SHIPGUN] = gun->s.number + 1;
			if ( level.time - cl->spaceTime < 250 && !( cl->ps.pm_flags & PMF_RESPAWNED ) && !( gunner->r.svFlags & SVF_BOT ) ) {
				// in there
				cl->spaceTime = 0;
				cl->cannon = gun;
				cl->fireLatch = 0;
				SitInGun( gun, gunner );
				continue;
			}
			// it aims where they look, a bit higher than it stands
			yaw = Limit( AngleSubtract( cl->ps.viewangles[YAW], gun->s.angles[YAW] ), -SHIPGUN_YAW, SHIPGUN_YAW );
			pitch = AngleNormalize180( cl->ps.viewangles[PITCH] );
			pitch = Limit( pitch - 2, -SHIPGUN_UP, SHIPGUN_DOWN );
			VectorSet( angles, pitch, gun->s.angles[YAW] + yaw, 0 );
			VectorCopy( angles, gun->s.apos.trBase );
			if ( !( cl->pers.cmd.buttons & BUTTON_ATTACK ) ) {
				cl->fireLatch = 1;
			} else if ( level.time - gun->s.time >= SHIPGUN_RELOAD && !( cl->ps.pm_flags & PMF_RESPAWNED ) && ( cl->fireLatch || ( gunner->r.svFlags & SVF_BOT ) ) ) {
				cl->fireLatch = 0;
				cl->ps.stats[STAT_HELD] |= HELD_TRIGGER;
				FireShipGun( gun, gunner, angles, cl->ps.powerups[PW_QUAD] ? 240 : 120 );
				cl->ps.velocity[0] += gun->s.generic1 ? 110 : -110;
				cl->ps.pm_flags |= PMF_TIME_KNOCKBACK;
				cl->ps.pm_time = 60;
			}
			continue;
		}
		gun->s.otherEntityNum = ENTITYNUM_NONE;
		if ( gun->s.time2 && level.time >= gun->s.time2 ) {
			FireShipGun( gun, NULL, gun->s.apos.trBase, 60 );
		}
	}

	// the crew, wherever it hides, keeps the fight going
	for ( k = 0 ; k < 2 ; k++ ) {
		s = &ships[k];
		if ( bg_ships[k].state != SHIP_AFLOAT || bg_ships[!k].state != SHIP_AFLOAT || !g_shipCrew.integer || level.intermissiontime ) {
			s->nextCrew = level.time + 5000;
			continue;
		}
		if ( level.time < s->nextCrew ) {
			continue;
		}
		s->nextCrew = level.time + 9000 + rand() % 9000;
		gun = guns[rand() % numGuns];
		if ( gun->ship != k + 1 || gun->s.otherEntityNum != ENTITYNUM_NONE || level.time - gun->s.time < SHIPGUN_RELOAD || gun->shipOffset[2] > SHIP_GUN + 10 ) {
			s->nextCrew = level.time + 300;		// (not those on deck: too many people there)
			continue;
		}
		VectorSet( gun->s.apos.trBase, crandom() * 5 - 1, gun->s.angles[YAW] + crandom() * 12, 0 );
		gun->s.time2 = level.time + SHIPGUN_FUSE;
	}
}

// ------------------------------------------------------------ the ropes

static void RopeHome( const gentity_t *rope, vec3_t out ) {
	VectorCopy( rope->r.currentOrigin, out );
	out[0] += ( SHIP_GAP - ROPE_HOME_X ) * ( rope->s.generic1 ? 1 : -1 );
	out[2] = bg_ships[rope->ship - 1].org[2] + ROPE_HOME_Z;
}

// (for the bots) p = close to where its end hangs, with the ship where it belongs
qboolean G_ShipRopeFree( const vec3_t p ) {
	int		i;

	for ( i = 0 ; i < numRopes ; i++ ) {
		if ( ropes[i]->ship - 1 == ( p[0] > 0 ) && fabs( ropes[i]->shipOffset[1] - p[1] ) < 60 ) {
			return ropes[i]->s.otherEntityNum == ENTITYNUM_NONE && level.time - ropes[i]->s.time > ROPE_BACK - 600;
		}
	}
	return qfalse;
}

static void LetGo( gentity_t *ent ) {
	gentity_t	*rope = ent->client->rope;

	ent->client->rope = NULL;
	ent->client->ropeNext = level.time + 900;
	ent->client->ps.pm_flags &= ~PMF_GRAPPLE_PULL;
	ent->client->ps.stats[STAT_ROPE] = 0;
	if ( rope && rope->s.otherEntityNum == ent->s.number ) {
		rope->s.otherEntityNum = ENTITYNUM_NONE;
		rope->s.time = level.time;
		VectorCopy( ent->client->ps.origin, rope->s.origin2 );
	}
}

static void RunRopes( gentity_t *ent ) {
	gclient_t	*cl = ent->client;
	gentity_t	*rope = cl->rope;
	int			i;
	vec3_t		at, d;
	float		x;

	if ( rope ) {
		VectorCopy( rope->r.currentOrigin, cl->ps.grapplePoint );
		// (jump: PM_SwingMove has let go already)
		x = ( cl->ps.origin[0] - rope->r.currentOrigin[0] ) * cl->ropeSide;
		if ( ent->health <= 0 || cl->ps.pm_type != PM_NORMAL || !( cl->ps.pm_flags & PMF_GRAPPLE_PULL ) || bg_ships[rope->ship - 1].state == SHIP_LOST
			|| Distance( cl->ps.origin, cl->ps.grapplePoint ) > ROPE_LENGTH + 150
			// (a bot: over there, and it doesn't get any further)
			|| ( ( ent->r.svFlags & SVF_BOT ) && x > 200 && cl->ps.velocity[0] * cl->ropeSide < 30 && level.time - cl->ropeNext > 0 ) ) {
			LetGo( ent );
			if ( ent->health > 0 && x > 200 && ( ent->r.svFlags & SVF_BOT ) ) {
				cl->ps.velocity[0] = 130 * cl->ropeSide;
			}
		}
		return;
	}
	if ( ent->health <= 0 || cl->ps.pm_type != PM_NORMAL || level.time < cl->ropeNext || cl->harpoon || ( cl->ps.pm_flags & PMF_GRAPPLE_PULL )
		|| level.time - cl->spaceTime > 300 ) {
		return;
	}
	for ( i = 0 ; i < numRopes ; i++ ) {
		rope = ropes[i];
		if ( rope->s.otherEntityNum != ENTITYNUM_NONE || level.time - rope->s.time < ROPE_BACK || bg_ships[rope->ship - 1].state == SHIP_LOST ) {
			continue;
		}
		RopeHome( rope, at );
		VectorSubtract( cl->ps.origin, at, d );
		if ( d[0] * d[0] + d[1] * d[1] > ROPE_GRAB * ROPE_GRAB || d[2] < -70 || d[2] > 60 ) {
			continue;
		}
		cl->spaceTime = 0;
		cl->rope = rope;
		cl->ropeSide = rope->s.generic1 ? -1 : 1;
		cl->ropeNext = level.time + 700;
		rope->s.otherEntityNum = ent->s.number;
		VectorCopy( rope->r.currentOrigin, cl->ps.grapplePoint );
		// (short enough that your feet get over the edge)
		cl->ps.stats[STAT_ROPE] = ROPE_LENGTH - 8;
		cl->ps.pm_flags |= PMF_GRAPPLE_PULL | PMF_JUMP_HELD;
		VectorSet( cl->ps.velocity, SWING_START * cl->ropeSide, 0, 60 );
		cl->ps.origin[2] += 6;
		return;
	}
}

// ------------------------------------------------------------ the sea

static void Shark_Think( gentity_t *shark ) {
	gentity_t	*prey = shark->enemy;
	vec3_t		to, d;
	float		dist, step = SHARK_SPEED * ( level.time - level.previousTime ) * 0.001f;
	trace_t		tr;
	int			i;

	shark->nextthink = level.time + 1;
	if ( shark->s.time2 || !prey || !prey->inuse || !prey->client || prey->health <= 0 || !prey->client->seaTime ) {
		if ( !shark->s.time2 ) {
			shark->s.time2 = level.time + 2500;		// down and away
		}
		if ( level.time > shark->s.time2 ) {
			for ( i = 0 ; i < MAX_SHARKS ; i++ ) {
				if ( sharks[i] == shark ) {
					sharks[i] = NULL;
				}
			}
			G_FreeEntity( shark );
			return;
		}
		AngleVectors( shark->s.apos.trBase, d, NULL, NULL );
		d[2] = -0.35f;
	} else {
		VectorCopy( prey->client->ps.origin, to );
		if ( to[2] > -14 ) {
			to[2] = -14;
		}
		if ( level.time < shark->timestamp ) {			// round, after a bite
			to[0] += 330 * cos( level.time * 0.0016f + shark->s.number );
			to[1] += 330 * sin( level.time * 0.0016f + shark->s.number );
		}
		VectorSubtract( to, shark->r.currentOrigin, d );
		dist = VectorNormalize( d );
		if ( level.time >= shark->timestamp && dist < 62 ) {
			shark->timestamp = level.time + 1900;
			G_AddEvent( shark, EV_BITE, 0 );
			G_Damage( prey, shark, shark, d, prey->client->ps.origin, SHARK_BITE, DAMAGE_NO_ARMOR, MOD_SHARK );
		}
	}
	// it can't turn on the spot
	AngleVectors( shark->s.apos.trBase, to, NULL, NULL );
	VectorMA( to, 0.22f, d, to );
	VectorNormalize( to );
	vectoangles( to, shark->s.apos.trBase );
	VectorMA( shark->r.currentOrigin, step, to, d );
	if ( d[2] > -12 ) {
		d[2] = -12;
	}
	trap_Trace( &tr, shark->r.currentOrigin, shark->r.mins, shark->r.maxs, d, shark->s.number, CONTENTS_SOLID );
	if ( tr.fraction < 1 && !tr.startsolid ) {
		shark->s.apos.trBase[YAW] += 40;		// a ship is in the way
		VectorCopy( tr.endpos, d );
	}
	VectorCopy( d, shark->r.currentOrigin );
	VectorCopy( d, shark->s.pos.trBase );
	trap_LinkEntity( shark );
}

static void InTheSea( gentity_t *ent ) {
	gclient_t	*cl = ent->client;
	gentity_t	*shark;
	int			i;
	float		w;

	if ( ent->health <= 0 || cl->ps.pm_type != PM_NORMAL || ent->waterlevel < 2 || BG_ShipAt( cl->ps.origin, 2 ) >= 0 ) {
		cl->seaTime = 0;
		return;
	}
	cl->seaTime += level.time - level.previousTime;
	if ( cl->seaTime < ( cl->ps.origin[1] < -2000 || fabs( cl->ps.origin[0] ) > 1800 || cl->ps.origin[1] > 2200 ? 1500 : SHARK_AFTER ) ) {
		return;
	}
	for ( i = 0 ; i < MAX_SHARKS ; i++ ) {
		if ( sharks[i] && sharks[i]->enemy == ent && !sharks[i]->s.time2 ) {
			return;
		}
	}
	for ( i = 0 ; i < MAX_SHARKS && sharks[i] ; i++ ) {
	}
	if ( i == MAX_SHARKS ) {
		return;
	}
	shark = sharks[i] = G_Spawn();
	shark->classname = "shark";
	shark->s.eType = ET_SHARK;
	shark->s.pos.trType = shark->s.apos.trType = TR_INTERPOLATE;
	shark->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	shark->enemy = ent;
	shark->think = Shark_Think;
	shark->nextthink = level.time + 1;
	VectorSet( shark->r.mins, -14, -14, -12 );
	VectorSet( shark->r.maxs, 14, 14, 8 );
	// from behind, and out of the open
	w = cl->ps.origin[0] > 1000 ? 0 : cl->ps.origin[0] < -1000 ? M_PI : -M_PI / 2;
	w += crandom() * 0.4f;
	VectorSet( shark->r.currentOrigin, cl->ps.origin[0] + 800 * cos( w ), cl->ps.origin[1] + 800 * sin( w ), -30 );
	VectorCopy( shark->r.currentOrigin, shark->s.pos.trBase );
	VectorSet( shark->s.apos.trBase, 0, w * 180 / M_PI + 180, 0 );
	trap_LinkEntity( shark );
}

// ------------------------------------------------------------ the brig

static void RunBrig( int ship ) {
	ship_t		*s = &ships[ship];
	int			i;
	gentity_t	*ent, *obstacle;
	vec3_t		v, offset, d;
	qboolean	held = qfalse, inside = qfalse;

	if ( !s->gate || !s->lever ) {
		return;
	}
	for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
		if ( !ent->inuse || !ent->client || ent->health <= 0 || ent->client->sess.sessionTeam == TEAM_SPECTATOR ) {
			continue;
		}
		BG_ToShip( ship, ent->client->ps.origin, v );
		if ( v[2] < SHIP_GUN || v[2] > SHIP_MAIN || fabs( v[0] ) > SHIP_SIDE + 10 ) {
			continue;
		}
		if ( fabs( v[0] - 102 ) < 46 && v[1] > -850 && v[1] < -775 ) {
			held = qtrue;
		}
		if ( v[1] < -874 && v[1] > -1050 ) {
			inside = qtrue;
		}
	}
	if ( held && !s->leverHeld && level.time > s->gateShut + 3000 && inside ) {
		s->gateShut = level.time + 7000;
		G_Sound( s->gate, CHAN_AUTO, G_SoundIndex( "sound/broadside/gate.wav" ) );
	}
	s->leverHeld = held;
	// 0 = shut, 64 to the side = open
	VectorClear( offset );
	offset[0] = level.time < s->gateShut ? 0 : ( ship ? -100 : 100 );
	s->gate->s.apos.trType = s->lever->s.apos.trType = TR_STATIONARY;
	if ( !VectorCompare( offset, s->gate->shipOffset ) ) {
		VectorSubtract( offset, s->gate->shipOffset, d );
		VectorCopy( offset, s->gate->shipOffset );
		if ( bg_ships[ship].state != SHIP_LOST ) {
			// (whoever stands in it gets pushed out of the way)
			G_ShipPush( s->gate, d, &obstacle );
			if ( !offset[0] ) {
				trap_LinkEntity( s->gate );
				for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
					if ( ent->inuse && ent->client && ent->health > 0 ) {
						BG_ToShip( ship, ent->client->ps.origin, v );
						if ( fabs( v[0] ) < 68 && fabs( v[1] + 861 ) < 30 && v[2] < SHIP_MAIN && v[2] > SHIP_GUN ) {
							ent->client->ps.origin[1] = bg_ships[ship].org[1] - 912;		// in with you
						}
					}
				}
			}
			G_Sound( s->gate, CHAN_AUTO, G_SoundIndex( "sound/broadside/creak.wav" ) );
		}
	}
	s->lever->s.frame = 0;
	VectorSet( s->lever->shipOffset, 0, level.time < s->gateShut ? 5 : 0, level.time < s->gateShut ? -12 : 0 );
}

// ------------------------------------------------------------ every frame

gentity_t *G_TestEntityPosition( gentity_t *ent );

/*
The island goes to there, with everybody on it, and what's in its way comes along. (One by one: for
G_MoverPush the first who can't move is the end of it, for all of them)
*/
/*
The island runs into somebody in the water: up the rock with them, and onto the beach. (Where there's a
roof they are pushed along in front, for that long)
*/
#define ISLE_LIFTS		72
static qboolean WashAshore( gentity_t *ent, int most ) {
	float	was = ent->client->ps.origin[2];
	int		up;

	for ( up = 2 ; up <= most && was + up < 120 ; up += up < 12 ? 2 : 6 ) {
		ent->client->ps.origin[2] = was + up;
		if ( !G_TestEntityPosition( ent ) ) {
			if ( ent->client->ps.velocity[2] < 0 ) {
				ent->client->ps.velocity[2] = 0;
			}
			VectorCopy( ent->client->ps.origin, ent->r.currentOrigin );
			trap_LinkEntity( ent );
			return qtrue;
		}
	}
	ent->client->ps.origin[2] = was;
	return qfalse;
}

/*
Somebody alive is where a ship or the island comes: next to where they are, there's room somewhere. And if
not, onto a ship that lies still
*/
static void Squeeze( gentity_t *ent ) {
	vec3_t		was, in, out;
	int			r, up, k;
	float		w;

	VectorCopy( ent->client->ps.origin, was );
	for ( r = 0 ; r <= 160 ; r += 20 ) {
		for ( up = 0 ; up <= 96 ; up += 12 ) {
			for ( k = 0 ; k < ( r ? 12 : 1 ) ; k++ ) {
				w = k * M_PI / 6;
				VectorSet( ent->client->ps.origin, was[0] + r * cos( w ), was[1] + r * sin( w ), was[2] + up );
				if ( !G_TestEntityPosition( ent ) ) {
					VectorCopy( ent->client->ps.origin, ent->r.currentOrigin );
					trap_LinkEntity( ent );
					return;
				}
			}
		}
	}
	for ( k = 0 ; k < 20 ; k++ ) {
		r = bg_ships[0].state != SHIP_AFLOAT || ( bg_ships[1].state == SHIP_AFLOAT && was[0] > 0 );
		if ( !G_BoardLanding( r, in, out ) ) {
			break;
		}
		VectorAdd( in, bg_ships[r].org, ent->client->ps.origin );
		ent->client->ps.origin[2] += 2;
		if ( !G_TestEntityPosition( ent ) ) {
			ent->client->ps.eFlags ^= EF_TELEPORT_BIT;
			VectorClear( ent->client->ps.velocity );
			VectorCopy( ent->client->ps.origin, ent->r.currentOrigin );
			trap_LinkEntity( ent );
			return;
		}
	}
	VectorCopy( was, ent->client->ps.origin );
}

static void MoveIsle( const vec3_t to ) {
	gentity_t	*hull = ships[2].hull, *ent;
	vec3_t		move, was;
	int			i;
	qboolean	on;

	VectorSubtract( to, hull->r.currentOrigin, move );
	if ( VectorLength( move ) < 0.001f ) {
		return;
	}
	VectorCopy( to, hull->r.currentOrigin );
	trap_LinkEntity( hull );
	for ( i = 0, ent = g_entities ; i < level.num_entities ; i++, ent++ ) {
		if ( !ent->inuse || !ent->r.linked || ent->ship ) {
			continue;		// (what belongs to it is carried)
		}
		if ( ent->client ? ent->client->ps.pm_type == PM_SPECTATOR || ent->client->ps.pm_type == PM_NOCLIP : !( ent->flags & FL_DROPPED_ITEM ) && !ent->physicsObject ) {
			continue;
		}
		on = ent->s.groundEntityNum == hull->s.number;
		if ( !on && ( fabs( ent->r.currentOrigin[0] - to[0] ) > 2500 || fabs( ent->r.currentOrigin[1] - ISLE_Y - to[1] ) > 3000 || G_TestEntityPosition( ent ) != hull ) ) {
			continue;
		}
		if ( !on && ent->client && ent->health > 0 && WashAshore( ent, ISLE_LIFTS ) ) {
			continue;
		}
		VectorCopy( ent->r.currentOrigin, was );
		if ( ent->client ) {
			VectorCopy( ent->client->ps.origin, was );
		}
		VectorAdd( ent->r.currentOrigin, move, ent->r.currentOrigin );
		VectorAdd( ent->s.pos.trBase, move, ent->s.pos.trBase );
		if ( ent->client ) {
			VectorAdd( ent->client->ps.origin, move, ent->client->ps.origin );
		}
		if ( G_TestEntityPosition( ent ) ) {
			// no room there. Where it was, then?
			VectorCopy( was, ent->r.currentOrigin );
			VectorCopy( was, ent->s.pos.trBase );
			if ( ent->client ) {
				VectorCopy( was, ent->client->ps.origin );
			}
			if ( G_TestEntityPosition( ent ) == hull && !( ent->client && ent->health > 0 && WashAshore( ent, 1000 ) ) ) {
				if ( ent->client && ent->health > 0 ) {
					Squeeze( ent );
				} else if ( ent->client ) {
					G_Damage( ent, hull, hull, NULL, NULL, 1000, 0, MOD_CRUSH );
				} else {
					G_FreeEntity( ent );
					continue;
				}
			}
			ent->s.groundEntityNum = ENTITYNUM_NONE;
		}
		trap_LinkEntity( ent );
	}
}

static void MoveHull( int ship, const vec3_t to ) {
	ship_t		*s = &ships[ship];
	vec3_t		move;
	gentity_t	*obstacle, *ent;
	int			i;

	VectorSubtract( to, s->hull->r.currentOrigin, move );
	if ( VectorLength( move ) < 0.001f ) {
		return;
	}
	if ( bg_ships[ship].state == SHIP_LOST ) {
		VectorCopy( to, s->hull->r.currentOrigin );
		trap_LinkEntity( s->hull );
		return;
	}
	if ( !G_ShipPush( s->hull, move, &obstacle ) ) {
		// it goes on anyway
		VectorCopy( to, s->hull->r.currentOrigin );
		trap_LinkEntity( s->hull );
		if ( bg_ships[ship].state != SHIP_COMING ) {
			return;
		}
		// with everybody on it, and whoever is in its way gets out of the way
		for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
			if ( !ent->inuse || !ent->client || !ent->r.linked || ent->health <= 0 || ent->client->ps.pm_type != PM_NORMAL ) {
				continue;
			}
			if ( ent->s.groundEntityNum == s->hull->s.number ) {
				VectorAdd( ent->client->ps.origin, move, ent->client->ps.origin );
				VectorCopy( ent->client->ps.origin, ent->r.currentOrigin );
				trap_LinkEntity( ent );
			}
			if ( G_TestEntityPosition( ent ) == s->hull ) {
				Squeeze( ent );
			}
		}
	}
}

const char *G_ShipName( int ship ) {
	return shipNames[ships[ship].name];
}

// the kraken has won
void G_ShipEaten( int ship ) {
	gentity_t	*te;

	if ( bg_ships[ship].state != SHIP_AFLOAT || bg_ships[!ship].state != SHIP_AFLOAT ) {
		return;
	}
	ships[ship].eaten = qtrue;
	ships[ship].broken = 1;
	SetState( ship, SHIP_GOING );
	te = G_TempEntity( vec3_origin, EV_SHIP_DOWN );
	te->s.generic1 = ship;
	te->r.svFlags |= SVF_BROADCAST;
	G_LogPrintf( "ShipEaten: %i %s after %i\n", ship, shipNames[ships[ship].name], level.time );
}

static void Swallow( int ship ) {
	int			i;
	gentity_t	*ent;

	for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
		if ( ent->inuse && ent->client && ent->health > 0 && ent->client->sess.sessionTeam != TEAM_SPECTATOR && BG_ShipAt( ent->client->ps.origin, 0 ) == ship
			&& ent->client->ps.origin[2] < 420 ) {
			G_Damage( ent, ships[ship].hull, ships[ship].hull, NULL, NULL, 1000, DAMAGE_NO_PROTECTION, MOD_KRAKEN );
		}
	}
}

// something new that goes with a ship. (at = in the world. ship -1 = whichever is there)
gentity_t *G_ShipSpawnOn( const vec3_t at, int ship, const char *classname, int eType ) {
	gentity_t	*ent = G_Spawn();

	if ( ship == -1 ) {
		ship = BG_OnIsle( at ) ? 2 : BG_ShipAt( at, 60 );
	}
	ent->classname = (char *)classname;
	ent->s.eType = eType;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	G_SetOrigin( ent, (float *)at );
	VectorCopy( at, ent->s.origin );
	ent->ship = ship < 0 ? 0 : ship + 1;
	if ( ship >= 0 ) {
		VectorSubtract( at, bg_ships[ship].org, ent->shipOffset );
	}
	return ent;
}

static void CarryAll( int ship );

static void RunShip( int ship ) {
	ship_t		*s = &ships[ship];
	bgShip_t	*bs = &bg_ships[ship];
	vec3_t		at, delta, base;
	float		speed, inside, was, t;
	int			msec, jaws, age = level.time - s->since;

	// where it got to since the last time (a new course starts from there, however long that was)
	BG_EvaluateTrajectory( &s->hull->s.pos, level.time, at );
	if ( bs->state != SHIP_COMING ) {
		s->sunk = -at[2];
	}

	switch ( bs->state ) {
	case SHIP_AFLOAT:
		t = Along( s->broken, deepAt );
		if ( ( isle == ISLE_NEAR || isle == ISLE_HERE ) && t > PUMPED ) {
			t = PUMPED;		// (they pump the water out. The holes stay)
		}
		if ( t != s->deep && level.time - s->hull->s.pos.trTime >= 200 ) {
			s->deep = t;
			VectorSet( base, 0, 0, -s->sunk );
			msec = fabs( t - s->sunk ) * 1000 / SINK_SPEED + 1;
			VectorSet( delta, 0, 0, ( s->sunk - t ) / ( msec * 0.001f ) );
			SetHull( s, TR_LINEAR_STOP, base, delta, msec );
		}
		break;
	case SHIP_GOING:
		// slowly at first
		jaws = s->eaten ? G_KrakenJaws( ship ) : 0;
		if ( !s->eaten && level.time >= s->nextCreak ) {
			// it comes apart
			s->nextCreak = level.time + 450 + rand() % 500;
			VectorSet( at, ( ship ? SHIP_GAP : -SHIP_GAP ) + crandom() * SHIP_SIDE, crandom() * SHIP_BOW, 40 + rand() % 300 );
			G_ShipBreak( ship, at, BREAKS_AT, ENTITYNUM_NONE );
		}
		if ( level.time - s->hull->s.pos.trTime >= 250 ) {
			t = age * 0.001f;
			VectorSet( base, 0, 0, -s->sunk );
			VectorSet( delta, 0, 0, jaws == 1 ? -30 : s->eaten ? -( 34 + 19 * t ) : -( 8 + 2.9f * t ) );
			SetHull( s, TR_LINEAR, base, delta, 0 );
		}
		if ( s->sunk > DROWNED || jaws == 2 ) {
			if ( s->eaten ) {
				Swallow( ship );
				BiteOff( ship );
			}
			SetState( ship, SHIP_LOST );
			HideThings( ship, qtrue );
			if ( s->eaten ) {
				break;			// (straight down with the kraken)
			}
			s->hull->s.apos.trType = TR_LINEAR_STOP;
			s->hull->s.apos.trTime = level.time;
			s->hull->s.apos.trDuration = 16000;
			VectorClear( s->hull->s.apos.trBase );
			VectorSet( s->hull->s.apos.trDelta, 0, 0, ship ? -1.1f : 1.1f );
		}
		break;
	case SHIP_LOST:
		if ( s->sunk < DIVE ) {
			if ( level.time - s->hull->s.pos.trTime >= 250 ) {
				t = age * 0.001f;
				VectorSet( base, 0, at[1], -s->sunk );
				speed = 40 + 8 * t;
				if ( speed > 170 ) {
					speed = 170;
				}
				if ( s->eaten ) {
					speed = t < 1.3f ? 14 : t > 4.5f ? 460 : 14 + 110 * ( t - 1.3f );
				}
				VectorSet( delta, 0, t < 4 || s->eaten ? 0 : -12 * ( t - 4 ), -speed );
				SetHull( s, TR_LINEAR, base, delta, 0 );
			}
		} else if ( isle == ISLE_LEFT && level.time - isleSince > 9000 ) {
			gentity_t	*te;

			// the next one
			s->name = NewName( ships[0].name, ships[1].name );
			s->hull->s.otherEntityNum2 = s->name;
			memset( &s->hull->s.apos, 0, sizeof( s->hull->s.apos ) );
			Whole( ship );
			VectorSet( delta, 0, SAIL_FROM, 0 );
			SetHull( s, TR_SAIL, vec3_origin, delta, SAIL_TIME );
			VectorCopy( delta, s->hull->r.currentOrigin );
			VectorCopy( delta, bs->org );
			SetState( ship, SHIP_COMING );
			te = G_TempEntity( vec3_origin, EV_SHIP_NEW );
			te->s.generic1 = ship;
			te->r.svFlags |= SVF_BROADCAST;
		}
		break;
	case SHIP_COMING:
		if ( age > SAIL_TIME ) {
			SetHull( s, TR_STATIONARY, vec3_origin, vec3_origin, 0 );
			SetState( ship, SHIP_AFLOAT );
			HideThings( ship, qfalse );
		}
		break;
	}

	BG_EvaluateTrajectory( &s->hull->s.pos, level.time, at );
	MoveHull( ship, at );
	VectorCopy( at, bs->org );
	if ( bs->state != SHIP_COMING ) {
		s->sunk = -at[2];
	}
	s->hull->s.frame = bs->state == SHIP_AFLOAT || bs->state == SHIP_COMING ? (int)( ( 1 - s->broken ) * 100 + 0.99f ) : 0;

	// the water inside
	was = s->flood->r.currentOrigin[2];
	if ( bs->state == SHIP_AFLOAT ) {
		inside = Along( s->broken, floodAt ) - s->sunk;
		// it rises slowly (and is pumped out quickly, when a new ship comes)
		t = ( level.time - level.previousTime ) * 0.001f;
		inside = inside > was ? ( inside > was + 13 * t ? was + 13 * t : inside ) : ( inside < was - 130 * t ? was - 130 * t : inside );
	} else {
		inside = bs->state == SHIP_GOING ? was + 39 * ( level.time - level.previousTime ) * 0.001f : 0;
	}
	if ( inside > 0 ) {
		inside = 0;
	}
	VectorSet( at, 0, 0, inside );
	VectorCopy( at, s->flood->r.currentOrigin );
	VectorCopy( at, s->flood->s.pos.trBase );
	s->flood->s.pos.trType = TR_INTERPOLATE;
	bs->flood = bs->state == SHIP_COMING ? -9999 : inside;

	// everything else
	RunBrig( ship );
	CarryAll( ship );
}

// everything that lies on a ship goes with it. What lies there and doesn't belong to it yet does from now on
static void CarryAll( int ship ) {
	ship_t		*s = &ships[ship];
	bgShip_t	*bs = &bg_ships[ship];
	int			i;
	gentity_t	*ent;

	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( !ent->inuse ) {
			continue;
		}
		if ( ent->ship == ship + 1 ) {
			if ( ent != s->hull && ent != s->flood ) {
				if ( ent->s.eType == ET_MOVER ) {
					ent->s.apos = s->hull->s.apos;
				}
				Carry( ent, s );
			}
		} else if ( !ent->ship && ent->item && ent->s.eType == ET_ITEM && ent->s.pos.trType == TR_STATIONARY
			&& ( ent->s.groundEntityNum == s->hull->s.number || ( g_entities[ent->s.groundEntityNum].shipBit && g_entities[ent->s.groundEntityNum].ship == ship + 1 ) ) && ( bs->state == SHIP_AFLOAT || bs->state == SHIP_GOING ) ) {
			// lies on the ship: it belongs to it now, what somebody dropped as well
			ent->ship = ship + 1;
			VectorSubtract( ent->r.currentOrigin, bs->org, ent->shipOffset );
		} else if ( ent->s.groundEntityNum == s->hull->s.number && bs->state == SHIP_LOST && ent->s.eType != ET_MISSILE ) {
			ent->s.groundEntityNum = ENTITYNUM_NONE;	// (things that somebody dropped)
		}
	}
}

// ------------------------------------------------------------ the island

/*
When a ship has gone down the other one looks for land. It lies there for a while, where the lost ship
was: its piers end at the rail. Then the ship sails on, the island stays behind, and so does whoever
is still on it. Nothing of that moves the ship. The sea stops (cgame/cg_ships.c), and the island comes.
*/
static void Course( float from, float to, int msec ) {
	vec3_t			at;
	trajectory_t	*tr = &sea->s.apos;

	BG_EvaluateTrajectory( tr, level.time, at );
	VectorCopy( at, tr->trBase );
	tr->trTime = level.time;
	tr->trDuration = msec;
	VectorSet( tr->trDelta, to, from, 0 );
	if ( isle != ISLE_NONE ) {
		// (it stays where it is in the sea)
		tr = &ships[2].hull->s.pos;
		BG_EvaluateTrajectory( tr, level.time, at );
		VectorCopy( at, tr->trBase );
		tr->trType = TR_COURSE;
		tr->trTime = level.time;
		tr->trDuration = msec;
		VectorSet( tr->trDelta, -to, -from, 0 );
	}
}

static void IsleState( int phase, int state ) {
	gentity_t	*ent = ships[2].hull;

	isle = phase;
	isleSince = level.time;
	bg_ships[2].state = state;
	ent->s.weapon = phase;
	ent->r.contents = phase == ISLE_NONE ? 0 : ships[2].contents;
	if ( phase == ISLE_NONE ) {
		ent->r.svFlags |= SVF_NOCLIENT;
	} else {
		ent->r.svFlags &= ~SVF_NOCLIENT;
	}
	trap_LinkEntity( ent );
}

// (for the treasure map)
int G_IslePhase( void ) {
	return isle;
}

// (after the first moments, when its things have found their places)
static void HideIsle( void ) {
	G_GhostsGone();
	IsleState( ISLE_NONE, SHIP_LOST );
	HideThings( 2, qtrue );
	SetHull( &ships[2], TR_STATIONARY, vec3_origin, vec3_origin, 0 );
	VectorClear( ships[2].hull->r.currentOrigin );
	VectorClear( ships[2].hull->s.origin );
	VectorClear( bg_ships[2].org );
	trap_LinkEntity( ships[2].hull );
}

// from here on this one is what bg_ships[2] and ships[2] are about
static void TakeLand( int land ) {
	if ( land < 0 || land >= LANDS || !lands[land] ) {
		land = 0;
	}
	bg_land = land;
	ships[2].hull = lands[land];
	ships[2].contents = landContents[land];
}

/*
The first moments: find out what lies on each of them. In the numbers of all of them it's as if they were
all made where the island is
*/
static void FindThings( void ) {
	gentity_t	*ent;
	int			i;

	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( !ent->inuse ) {
			continue;
		}
		if ( !ent->ship && ent->item && ent->s.eType == ET_ITEM && !( ent->flags & FL_DROPPED_ITEM ) && fabs( ent->r.currentOrigin[1] ) > -ISLE_Y - ISLE_LONG ) {
			ent->ship = 3;
			ent->land = ent->r.currentOrigin[1] > 0 ? 1 + (int)( ( ent->r.currentOrigin[1] - 3000 ) / LAND_APART ) : 0;
			VectorCopy( ent->r.currentOrigin, ent->shipOffset );
			ent->shipOffset[1] -= ent->land * LAND_APART;
		}
	}
}

static void RunIsle( void ) {
	ship_t			*s = &ships[2];
	gentity_t		*ent;
	vec3_t			at;
	int				i, alone, age = level.time - isleSince;
	float			y;

	if ( !s->hull || !sea ) {
		return;
	}
	BG_EvaluateTrajectoryDelta( &sea->s.apos, level.time, at );
	bg_sailing = at[1] / SAIL_SPEED;
	alone = bg_ships[0].state == SHIP_LOST ? 1 : bg_ships[1].state == SHIP_LOST ? 0 : -1;

	switch ( isle ) {
	case ISLE_NONE:
		if ( !s->since ) {
			// the map has just begun
			if ( age < 1500 ) {
				FindThings();
				return;
			}
			s->since = 1;
			things = qfalse;
			for ( i = LANDS - 1 ; i >= 0 ; i-- ) {
				if ( lands[i] ) {
					TakeLand( i );
					HideIsle();
				}
			}
			return;
		}
		if ( alone < 0 || bg_ships[alone].state != SHIP_AFLOAT || level.time - ships[!alone].since < ISLE_WAITS ) {
			return;
		}
		// under full sail, until it's time to slow down. The places take turns
		TakeLand( g_land.integer >= 0 ? g_land.integer : nextLand );
		s->since = 1;
		nextLand = ( bg_land + 1 ) % LANDS;
		VectorSet( at, alone ? -ISLE_X : ISLE_X, ( bg_land == LAND_CAVE ? CAVE_FROM : ISLE_FROM ) - ISLE_Y, 0 );
		SetHull( s, TR_STATIONARY, at, vec3_origin, 0 );
		VectorCopy( at, s->hull->r.currentOrigin );
		VectorCopy( at, bg_ships[2].org );
		IsleState( ISLE_NEAR, SHIP_COMING );
		Course( SAIL_SPEED, ISLE_SPEED, 3000 );
		s->warned = 0;
		s->hull->s.time2 = 0;
		G_LogPrintf( "Island: %i ahead of %i after %i\n", bg_land, alone, level.time );
		break;
	case ISLE_NEAR:
		BG_EvaluateTrajectory( &s->hull->s.pos, level.time, at );
		y = at[1] + ISLE_Y;
		if ( !s->warned && y <= ISLE_SPEED * ISLE_SLOWS * 0.0005f ) {
			s->warned = 1;
			// (exactly there in the end, however long a frame was)
			Course( y * 2000 / ISLE_SLOWS, 0, ISLE_SLOWS );
			isleSince = level.time;
		} else if ( s->warned && age > ISLE_SLOWS ) {
			i = ( g_ashore.integer < 20 ? 20 : g_ashore.integer ) * 1000;
			IsleState( ISLE_HERE, SHIP_AFLOAT );
			VectorSet( at, bg_ships[2].org[0], -ISLE_Y, 0 );
			SetHull( s, TR_STATIONARY, at, vec3_origin, 0 );
			s->hull->s.time2 = level.time + i;
			G_LogPrintf( "Island: there after %i\n", level.time );
		}
		break;
	case ISLE_HERE:
		if ( bg_ships[2].state == SHIP_AFLOAT && level.time > s->hull->s.time2 - ISLE_WARNS ) {
			bg_ships[2].state = SHIP_GOING;
			G_AddEvent( s->hull, EV_SHIP_NEW, 0 );
		}
		if ( level.time > s->hull->s.time2 ) {
			IsleState( ISLE_LEFT, SHIP_COMING );
			Course( 0, ISLE_SPEED, 10000 );
			G_LogPrintf( "Island: left after %i\n", level.time );
		}
		break;
	case ISLE_LEFT:
		// (the drowned dead come for whoever is still there, see below. That's nearly always enough)
		if ( bg_ships[2].org[1] + ISLE_Y < -5700 ) {
			for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
				if ( G_Marooned( ent ) ) {
					G_Damage( ent, NULL, NULL, NULL, NULL, 100000, DAMAGE_NO_PROTECTION, MOD_MAROONED );
				}
			}
		}
		if ( bg_ships[2].org[1] + ISLE_Y < -6200 && alone < 0 ) {
			HideIsle();
			things = qfalse;
			Course( ISLE_SPEED, SAIL_SPEED, 5000 );
			return;
		}
		break;
	}
	if ( isle == ISLE_NONE ) {
		return;
	}
	BG_EvaluateTrajectory( &s->hull->s.pos, level.time, at );
	MoveIsle( at );
	VectorCopy( at, bg_ships[2].org );
	bg_ships[2].flood = -9999;
	y = fabs( at[1] + ISLE_Y );
	if ( things != ( y < ISLE_FAR ) ) {
		things = y < ISLE_FAR;
		HideThings( 2, !things );
	}
	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( ent->inuse && ent->ship == 3 && ent->land == bg_land && ent != s->hull ) {
			Carry( ent, s );
		}
	}
	if ( isle == ISLE_LEFT ) {
		G_GhostsFrame( level.time - isleSince );
	}
}

void G_ShipsFrame( void ) {
	int			i;
	gentity_t	*spot = NULL;
	vec3_t		v;

	if ( !ships[0].hull || !ships[1].hull ) {
		return;
	}
	for ( i = 0 ; i < 2 ; i++ ) {
		RunShip( i );
	}
	if ( ++frames == 9 ) {				// (see LinkBit)
		BitsThere( &ships[0], bg_ships[0].state == SHIP_LOST );
		BitsThere( &ships[1], bg_ships[1].state == SHIP_LOST );
	}
	while ( ( spot = G_Find( spot, FOFS( classname ), "info_player_deathmatch" ) ) != NULL ) {
		if ( !spot->ship ) {
			spot->ship = fabs( spot->s.origin[1] ) > -ISLE_Y - ISLE_LONG ? 3 : 1 + ( spot->s.origin[0] > 0 );
			VectorCopy( spot->s.origin, spot->shipOffset );
			if ( spot->ship == 3 && spot->s.origin[1] > 0 ) {
				spot->land = 1 + (int)( ( spot->s.origin[1] - 3000 ) / LAND_APART );
				spot->shipOffset[1] -= spot->land * LAND_APART;
			}
		}
		VectorAdd( spot->shipOffset, bg_ships[spot->ship - 1].org, v );
		VectorCopy( v, spot->s.origin );
	}
	RunIsle();
	RunGuns();
}

void G_ShipsPlayer( gentity_t *ent ) {
	RunRopes( ent );
	Fly( ent );
	InTheSea( ent );
	if ( ent->client->cannon && ( ent->health <= 0 || ent->client->sess.sessionTeam == TEAM_SPECTATOR ) ) {
		OutOfGun( ent );
	}
}

// can you start here?
qboolean G_ShipsSpotOk( gentity_t *spot, int team ) {
	int		ship = spot->ship - 1;

	if ( ship < 0 ) {
		return qtrue;
	}
	if ( ship == 2 ) {			// on the island, while there's time enough to do something there
		return isle == ISLE_HERE && spot->land == bg_land && ships[2].hull->s.time2 - level.time > ISLE_LAST;
	}
	if ( bg_ships[ship].state != SHIP_AFLOAT || spot->s.origin[2] - 24 < ( spot->shipOffset[2] < SHIP_MAIN ? bg_ships[ship].flood + 4 : 2 ) ) {
		return qfalse;
	}
	if ( g_gametype.integer >= GT_TEAM && bg_ships[team == TEAM_BLUE].state == SHIP_AFLOAT ) {
		return ship == ( team == TEAM_BLUE );		// red: the black ship
	}
	return qtrue;
}

// ------------------------------------------------------------ a new version during a match

/*
The map starts again, with the ships whole and side by side, and then everything has to be where it was:
which ship is there and how deep it lies, the land and how long the ship stays, what the kraken is doing.
(g_live.c, see LIVE_STATE there.) Times are saved as "so long ago", all places of things as where they
are on a ship that isn't sunk at all, and on an island that's where it was made.
*/
#define LIVE_WAITS		8000	// ms until nobody is expected back any more

qboolean G_LiveWaits( void ) {
	return liveSince && level.time - liveSince < LIVE_WAITS;
}

int G_StateInt( char **p ) {
	return atoi( COM_Parse( p ) );
}

void G_StateVec( char **p, vec3_t v ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		v[i] = atof( COM_Parse( p ) );
	}
}

static void PutCourse( livePut_t put, const trajectory_t *tr ) {
	put( va( " %i %i %i %f %f %f %f %f %f", tr->trType, level.time - tr->trTime, tr->trDuration, tr->trBase[0], tr->trBase[1], tr->trBase[2],
		tr->trDelta[0], tr->trDelta[1], tr->trDelta[2] ) );
}

static void GetCourse( char **p, trajectory_t *tr ) {
	tr->trType = G_StateInt( p );
	if ( tr->trType < 0 || tr->trType > TR_COURSE ) {
		tr->trType = TR_STATIONARY;
	}
	tr->trTime = level.time - G_StateInt( p );
	tr->trDuration = G_StateInt( p );
	G_StateVec( p, tr->trBase );
	G_StateVec( p, tr->trDelta );
}

void G_StateSave( livePut_t put ) {
	int		i, k;
	ship_t	*s;

	if ( !ships[0].hull || !ships[1].hull || !ships[2].hull || !sea ) {
		return;
	}
	for ( i = 0 ; i < 2 ; i++ ) {
		s = &ships[i];
		put( va( "ship %i %i %i %i %f %f %f %i %i %i %i %f", i, bg_ships[i].state, level.time - s->since, s->name, s->broken, s->sunk, s->deep,
			s->eaten, s->warned, s->nextCrew - level.time, 0, s->flood->r.currentOrigin[2] ) );
		PutCourse( put, &s->hull->s.pos );
		PutCourse( put, &s->hull->s.apos );
		put( va( "\nbits %i %i %i %i\n", i, s->gone[0], s->gone[1], s->gone[2] ) );
		for ( k = 0 ; k < level.maxclients ; k++ ) {
			if ( s->by[k] ) {
				put( va( "shipby %i %i %f\n", i, k, s->by[k] ) );
			}
		}
	}
	put( "sea" );
	PutCourse( put, &sea->s.apos );
	put( "\n" );
	s = &ships[2];
	put( va( "isle %i %i %i %i %i %i %i", isle, bg_ships[2].state, level.time - isleSince, bg_land, nextLand, s->warned, s->hull->s.time2 - level.time ) );
	PutCourse( put, &s->hull->s.pos );
	put( "\n" );
	G_KrakenSave( put );
	G_BoardersSave( put );
	G_DeckSave( put );
	G_ShoreSave( put );
	G_VoodooSave( put );
	G_MireSave( put );
}

// an item in the numbers of the map
void G_StateHome( const gentity_t *ent, vec3_t out ) {
	if ( !ent->ship ) {
		VectorCopy( ent->s.origin, out );
		return;
	}
	VectorCopy( ent->shipOffset, out );
	G_ShoreHome( ent, out );
	G_MireHome( ent, out );
	if ( ent->ship == 3 ) {
		out[1] += ent->land * LAND_APART;
	}
}

qboolean G_StateAway( const gentity_t *ent ) {
	return ent->shipHidden;
}

qboolean G_StateHas( const gentity_t *ent ) {
	return ( ent->flags & FL_DROPPED_ITEM ) && ent->item->giType == IT_WEAPON && ent->item->giTag == WP_MAP;
}

gentity_t *G_StateUnder( gentity_t *ent, vec3_t origin ) {
	gclient_t	*cl = ent->client;
	int			ship;

	if ( cl->cannon ) {
		GunStand( cl->cannon, origin );
		origin[2] += 2;
	}
	if ( isle != ISLE_NONE && BG_OnIsle( origin ) && BG_ShipAt( origin, 0 ) < 0 ) {
		return ships[2].hull;
	}
	ship = BG_ShipAt( origin, 0 );
	return ship < 0 ? NULL : ships[ship].hull;
}

/*
The items have just fallen to the ground, with the ships where they were made. Now is the moment to
find out what belongs where, before anything moves
*/
void G_StateBegin( void ) {
	int		i;

	if ( !ships[0].hull || !ships[1].hull || !ships[2].hull || !sea ) {
		return;
	}
	liveSince = level.time;
	liveOld = qtrue;
	FindThings();
	CarryAll( 0 );
	CarryAll( 1 );
	for ( i = LANDS - 1 ; i >= 0 ; i-- ) {
		if ( lands[i] ) {
			TakeLand( i );
			HideIsle();
		}
	}
	ships[2].since = 1;
	things = qfalse;
}

static void ShipBack( char **p ) {
	int		ship = G_StateInt( p ) & 1, state = G_StateInt( p ), age = G_StateInt( p ), i;
	ship_t	*s = &ships[ship];

	if ( state < 0 || state > SHIP_COMING ) {
		state = SHIP_AFLOAT;
	}
	SetState( ship, state );
	s->since = level.time - age;
	i = G_StateInt( p );
	s->name = i < 0 || i >= NUM_NAMES ? 0 : i;
	s->hull->s.otherEntityNum2 = s->name;
	s->broken = atof( COM_Parse( p ) );
	s->sunk = atof( COM_Parse( p ) );
	s->deep = atof( COM_Parse( p ) );
	s->eaten = G_StateInt( p );
	s->warned = G_StateInt( p );
	s->nextCrew = level.time + G_StateInt( p );
	s->gone[0] = G_StateInt( p );		// (only in old ones: the first four pieces)
	BitsThere( s, state == SHIP_LOST );
	VectorSet( s->flood->r.currentOrigin, 0, 0, atof( COM_Parse( p ) ) );
	VectorCopy( s->flood->r.currentOrigin, s->flood->s.pos.trBase );
	bg_ships[ship].flood = state == SHIP_COMING ? -9999 : s->flood->r.currentOrigin[2];
	GetCourse( p, &s->hull->s.pos );
	GetCourse( p, &s->hull->s.apos );
	BG_EvaluateTrajectory( &s->hull->s.pos, level.time, s->hull->r.currentOrigin );
	VectorCopy( s->hull->r.currentOrigin, bg_ships[ship].org );
	trap_LinkEntity( s->hull );
	if ( state == SHIP_LOST || state == SHIP_COMING ) {
		HideThings( ship, qtrue );
	}
	CarryAll( ship );
}

static void IsleBack( char **p ) {
	int			phase = G_StateInt( p ), state = G_StateInt( p ), age = G_StateInt( p ), land = G_StateInt( p ), next = G_StateInt( p ), i;
	ship_t		*s = &ships[2];
	gentity_t	*ent;

	nextLand = next < 0 || next >= LANDS ? 0 : next;
	if ( land < 0 || land >= LANDS || !lands[land] || phase <= ISLE_NONE || phase > ISLE_LEFT ) {
		isleSince = level.time - age;
		for ( i = 0 ; i < 11 ; i++ ) {
			COM_Parse( p );		// (the rest of the line)
		}
		return;
	}
	TakeLand( land );
	IsleState( phase, state );
	isleSince = level.time - age;
	s->warned = G_StateInt( p );
	s->hull->s.time2 = level.time + G_StateInt( p );
	GetCourse( p, &s->hull->s.pos );
	BG_EvaluateTrajectory( &s->hull->s.pos, level.time, s->hull->r.currentOrigin );
	VectorCopy( s->hull->r.currentOrigin, bg_ships[2].org );
	bg_ships[2].flood = -9999;
	trap_LinkEntity( s->hull );
	things = fabs( bg_ships[2].org[1] + ISLE_Y ) < ISLE_FAR;
	if ( things ) {
		HideThings( 2, qfalse );
	}
	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( ent->inuse && ent->ship == 3 && ent->land == bg_land && ent != s->hull ) {
			Carry( ent, s );
		}
	}
}

qboolean G_StateLine( const char *token, char **p ) {
	int		i, k;

	if ( !ships[0].hull || !ships[1].hull || !ships[2].hull || !sea ) {
		return qfalse;
	}
	if ( !strcmp( token, "ship" ) ) {
		ShipBack( p );
	} else if ( !strcmp( token, "bits" ) ) {
		liveOld = qfalse;
		i = G_StateInt( p ) & 1;
		for ( k = 0 ; k < 3 ; k++ ) {
			ships[i].gone[k] = G_StateInt( p );
		}
		BitsThere( &ships[i], bg_ships[i].state == SHIP_LOST );
	} else if ( !strcmp( token, "shipby" ) ) {
		i = G_StateInt( p ) & 1;
		k = G_StateInt( p ) & ( MAX_CLIENTS - 1 );
		ships[i].by[k] = atof( COM_Parse( p ) );
	} else if ( !strcmp( token, "sea" ) ) {
		GetCourse( p, &sea->s.apos );
	} else if ( !strcmp( token, "isle" ) ) {
		IsleBack( p );
	} else {
		return G_KrakenLine( token, p ) || G_BoardersLine( token, p ) || G_DeckLine( token, p ) || G_ShoreLine( token, p ) || G_VoodooLine( token, p ) || G_MireLine( token, p );
	}
	return qtrue;
}

// which moving thing a player stood on: there were more of them, when a ship had few pieces
int G_StateMover( int number ) {
	static const int	now[10] = { 0, 0, 0, 1, 0, 0, 0, 0, 2, 3 };

	if ( !liveOld ) {
		return number;
	}
	return number < 20 ? number / 10 * 4 + now[number % 10] : number - 12;
}

void G_StateEnd( void ) {
	vec3_t	v;

	if ( sea ) {
		BG_EvaluateTrajectoryDelta( &sea->s.apos, level.time, v );
		bg_sailing = v[1] / SAIL_SPEED;
	}
	G_KrakenLoaded();
}

// a match that was saved by a version that only knew how broken the ships are
void G_ShipsLoad( int ship, int broken, const char *name ) {
	ship_t	*s = &ships[ship & 1];
	int		n = atoi( name );
	vec3_t	at;

	if ( !s->hull || broken < 0 || broken > 999 || n < 0 || n >= NUM_NAMES ) {
		return;
	}
	s->broken = broken * 0.001f;
	s->name = n;
	s->hull->s.otherEntityNum2 = n;
	s->warned = s->broken > 0.75f ? 2 : s->broken > 0.4f;
	s->sunk = s->deep = Along( s->broken, deepAt );
	VectorSet( at, 0, 0, -s->sunk );
	VectorCopy( at, s->hull->r.currentOrigin );
	VectorCopy( at, bg_ships[ship & 1].org );
	SetHull( s, TR_STATIONARY, at, vec3_origin, 0 );
	s->hull->s.pos.trTime = 0;
	VectorSet( s->flood->r.currentOrigin, 0, 0, Along( s->broken, floodAt ) - s->sunk );
	trap_LinkEntity( s->hull );
	CarryAll( ship & 1 );
}

// ------------------------------------------------------------ for tests

qboolean G_ShipsCommand( const char *cmd ) {
	char		s[64];
	int			i;
	vec3_t		v;
	float		f[5];
	gclient_t	*cl;

	if ( !Q_stricmp( cmd, "shipspots" ) ) {		// where would you start, 1000 times
		int		n[4];
		vec3_t	a;

		memset( n, 0, sizeof( n ) );
		for ( i = 0 ; i < 1000 ; i++ ) {
			n[SelectSpawnPoint( level.clients[0].ps.origin, v, a, qfalse )->ship & 3]++;
		}
		G_Printf( "SPOTS isle %i left %i: black %i red %i island %i\n", isle, isle == ISLE_HERE ? ships[2].hull->s.time2 - level.time : 0, n[1], n[2], n[3] );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipput" ) ) {		// player x y z yaw pitch
		trap_Argv( 1, s, sizeof( s ) );
		i = atoi( s ) & ( MAX_CLIENTS - 1 );
		cl = &level.clients[i];
		for ( i = 0 ; i < 5 ; i++ ) {
			trap_Argv( 2 + i, s, sizeof( s ) );
			f[i] = atof( s );
		}
		if ( cl->pers.connected == CON_CONNECTED ) {
			VectorSet( v, f[0], f[1], f[2] );
			TeleportPlayer( &g_entities[cl - level.clients], v, vec3_origin );
			VectorClear( cl->ps.velocity );
			cl->ps.groundEntityNum = ENTITYNUM_NONE;
			cl->ps.pm_time = 1;
			VectorSet( v, f[4], f[3], 0 );
			SetClientViewAngle( &g_entities[cl - level.clients], v );
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipsail" ) ) {		// away from the island, now
		if ( isle == ISLE_HERE ) {
			ships[2].hull->s.time2 = level.time;
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shiphurt" ) ) {		// ship damage (%)
		trap_Argv( 1, s, sizeof( s ) );
		i = atoi( s ) & 1;
		trap_Argv( 2, s, sizeof( s ) );
		G_ShipsHurt( i, atof( s ) * 0.01f * SHIP_HEALTH, NULL, NULL );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipwalk" ) ) {		// ship, height of a floor: a plan of where a player fits (src/broadside/tools/walk.py)
		vec3_t	mins, maxs, from, to;
		trace_t	tr;
		int		x, y;
		char	line[64];

		VectorSet( mins, -15, -15, -24 );
		VectorSet( maxs, 15, 15, 32 );
		trap_Argv( 1, s, sizeof( s ) );
		if ( atoi( s ) == 2 ) {			// the island: how high your feet are, and / = too steep
			char	row[400];

			for ( y = -1920 ; y <= 1920 ; y += 24 ) {
				row[0] = 0;
				for ( x = -1248 ; x <= 1248 ; x += 24 ) {
					VectorSet( from, x + bg_ships[2].org[0], y + ISLE_Y + bg_ships[2].org[1], 900 );
					VectorCopy( from, to );
					to[2] = -200;
					trap_Trace( &tr, from, mins, maxs, to, ENTITYNUM_NONE, MASK_PLAYERSOLID );
					i = ( tr.endpos[2] - 24 + 200 ) / 4;
					Q_strcat( row, sizeof( row ), va( "%c%c%c", 'A' + i / 26, 'A' + i % 26, tr.plane.normal[2] < 0.7f ? '/' : '.' ) );
				}
				G_Printf( "IWALK %i %s\n", y, row );
			}
			return qtrue;
		}
		i = atoi( s ) & 1;
		trap_Argv( 2, s, sizeof( s ) );
		for ( y = -1062 ; y <= 1098 ; y += 12 ) {
			for ( x = 0 ; x < 49 ; x++ ) {
				VectorSet( from, ( i ? SHIP_GAP : -SHIP_GAP ) + ( x - 24 ) * 12, y + bg_ships[i].org[1], atof( s ) + bg_ships[i].org[2] + 25 );
				VectorCopy( from, to );
				line[x] = '#';
				for ( from[2] += 72 ; from[2] >= to[2] ; from[2] -= 18 ) {
					trap_Trace( &tr, from, mins, maxs, to, ENTITYNUM_NONE, MASK_PLAYERSOLID );
					if ( !tr.startsolid ) {
						to[2] -= 40;
						trap_Trace( &tr, from, mins, maxs, to, ENTITYNUM_NONE, MASK_PLAYERSOLID );
						to[2] += 40;
						// how high you stand: a = on the floor, b = up to 6 higher ... z = it's a hole
						line[x] = tr.fraction == 1 ? 'z' : 'a' + (int)( ( tr.endpos[2] - to[2] + 5 ) / 6 );
						if ( tr.endpos[2] < to[2] - 4 ) {
							line[x] = 'y';
						}
						break;
					}
				}
			}
			line[x] = 0;
			G_Printf( "WALK %i %i %i %s\n", i, atoi( s ), y, line );
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipbreak" ) ) {	// ship [so many, or piece -n]
		trap_Argv( 1, s, sizeof( s ) );
		i = atoi( s ) & 1;
		trap_Argv( 2, s, sizeof( s ) );
		if ( s[0] == '-' ) {
			if ( atoi( s + 1 ) < ships[i].numBits ) {
				BitOff( &ships[i], atoi( s + 1 ) );
			}
		} else {
			int		n;

			for ( n = atoi( s ) ; n > 0 ; n-- ) {
				VectorSet( v, ( i ? SHIP_GAP : -SHIP_GAP ) + crandom() * SHIP_SIDE, crandom() * SHIP_BOW, 40 + rand() % 500 );
				G_ShipBreak( i, v, 3000, ENTITYNUM_NONE );
			}
		}
		{
			int		n, k;

			for ( n = k = 0 ; k < ships[i].numBits ; k++ ) {
				n += BitGone( &ships[i], k );
			}
			G_Printf( "BITS %i: %i of %i gone %x %x %x\n", i, n, ships[i].numBits, ships[i].gone[0], ships[i].gone[1], ships[i].gone[2] );
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipitems" ) ) {		// how high over its ship each thing lies, and is it there?
		gentity_t	*ent;

		for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
			if ( ent->inuse && ( ( ent->s.eType == ET_ITEM && ent->item ) || ent->s.eType == ET_BREAKABLE ) ) {
				G_StateHome( ent, v );
				if ( ent->flags & FL_DROPPED_ITEM ) {
					VectorCopy( ent->r.currentOrigin, v );
				}
				G_Printf( "THING %s %s ship %i land %i home %i %i %i over %i there %i back %i\n", ent->classname, ( ent->flags & FL_DROPPED_ITEM ) ? "dropped" : "", ent->ship, ent->land,
					(int)v[0], (int)v[1], (int)v[2], ent->ship ? (int)( ent->r.currentOrigin[2] - bg_ships[ent->ship - 1].org[2] ) : 0,
					ent->r.contents != 0, ent->nextthink > 0 ? ( ent->nextthink - level.time ) / 1000 : -1 );
			}
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "ships" ) ) {
		G_Printf( "ISLE phase %i since %i at %i %i land %i\n", isle, level.time - isleSince, (int)bg_ships[2].org[0], (int)( bg_ships[2].org[1] + ISLE_Y ), bg_land );
		for ( i = 0 ; i < 2 ; i++ ) {
			G_Printf( "SHIP %i %s state %i broken %i%% at %i %i flood %i t %i\n", i, shipNames[ships[i].name], bg_ships[i].state, (int)( ships[i].broken * 100 ),
				(int)bg_ships[i].org[1], (int)bg_ships[i].org[2], (int)ships[i].flood->r.currentOrigin[2], level.time );
		}
		for ( i = 0 ; i < level.maxclients ; i++ ) {
			cl = &level.clients[i];
			if ( cl->pers.connected == CON_CONNECTED ) {
				G_Printf( "WHO %i %s at %i %i %i v %i %i %i yaw %i pitch %i ground %i water %i rope %i gun %i line %i sea %i hp %i t %i weapon %i score %i %s\n", i, cl->pers.netname,
					(int)cl->ps.origin[0], (int)cl->ps.origin[1], (int)cl->ps.origin[2], (int)cl->ps.velocity[0], (int)cl->ps.velocity[1], (int)cl->ps.velocity[2],
					(int)cl->ps.viewangles[YAW], (int)cl->ps.viewangles[PITCH], cl->ps.groundEntityNum, g_entities[i].waterlevel, cl->ps.stats[STAT_ROPE],
					cl->ps.stats[STAT_SHIPGUN], cl->ps.stats[STAT_LINE], cl->seaTime, cl->ps.stats[STAT_HEALTH], level.time, cl->ps.weapon, cl->ps.persistant[PERS_SCORE],
					( g_entities[i].r.svFlags & SVF_BOT ) ? G_ShipBotSays( i ) : "" );
				if ( cl->ps.stats[STAT_HEALTH] > 0 && cl->sess.sessionTeam != TEAM_SPECTATOR ) {
					trace_t	tr;

					trap_Trace( &tr, cl->ps.origin, g_entities[i].r.mins, g_entities[i].r.maxs, cl->ps.origin, i, MASK_PLAYERSOLID );
					if ( tr.startsolid ) {
						G_Printf( "INSIDE %i at %i %i %i of %i %s %s bit %i t %i\n", i, (int)cl->ps.origin[0], (int)cl->ps.origin[1], (int)( cl->ps.origin[2] - bg_ships[0].org[2] ),
							tr.entityNum, g_entities[tr.entityNum].classname, g_entities[tr.entityNum].model ? g_entities[tr.entityNum].model : "", g_entities[tr.entityNum].shipBit, level.time );
					}
				}
			}
		}
		return qtrue;
	}
	return qfalse;
}
